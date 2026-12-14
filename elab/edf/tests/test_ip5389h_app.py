"""Run real application diagnostics against the EDF mock register fixture."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class Ip5389hAppTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory(prefix="xled-ip5389-app-")
        cls.addClassCleanup(cls.directory.cleanup)
        root = Path(__file__).resolve().parent
        cls.exe = Path(cls.directory.name) / "test_app.exe"
        mock = Path(cls.directory.name)
        (mock / "elab_export.h").write_text(
            '#define ELAB_POLL_EXPORT(f, ms) void (*host_ip_poll)(void) = f;\n'
            '#define ELAB_INIT_EXPORT_AUTO_DEP1(f, d) '
            '__attribute__((used)) static void (*host_init_##f)(void) = f;\n')
        subprocess.run([
            "gcc", "-std=c99", "-Wall", "-Wextra", "-Werror",
            "-DIP5389H_APP_HOST_TEST",
            "-include", str(root / "i2c_host_port.h"),
            "-I", str(mock),
            "-I", str(root / "../user"),
            "-I", str(root / "../../common"),
            str(root / "test_ip5389h_app.c"),
            str(root / "../normal/elab_i2c.c"),
            str(root / "../normal/elab_i2c_gpio.c"),
            str(root / "../user/lab_ip5389h.c"),
            str(root / "../../../../app/ip5389h_app.c"),
            str(root / "../../common/elab_log.c"),
            "-o", str(cls.exe),
        ], check=True)

    def output(self, scenario):
        result = subprocess.run([str(self.exe), scenario], check=True,
                                capture_output=True, timeout=10)
        text = result.stdout.decode("utf-8")
        self.assertIn("APP_TEST_PASS", text)
        return text

    def test_healthy_chinese_report(self):
        text = self.output("healthy")
        self.assertIn("充电阶段：恒流充电", text)
        self.assertIn("正在充电：是", text)
        self.assertIn("系统过流标志：否", text)
        self.assertIn("本命令未写入配置", text)

    def test_full_is_not_reported_as_charging(self):
        text = self.output("full")
        self.assertIn("正在充电：否，已充满：是", text)

    def test_timeout_does_not_print_uninitialized_measurements(self):
        text = self.output("timeout")
        self.assertIn("超时", text)
        self.assertNotIn("电池电压：", text)
        self.assertNotIn("原始寄存器：0x30=", text)

    def test_invalid_soc_is_identified(self):
        text = self.output("invalid-soc")
        self.assertIn("电量超出 0~100%", text)
        self.assertIn("存在读取失败或无效数据", text)

    def test_latched_fault_explanation(self):
        text = self.output("fault")
        self.assertIn("系统过流标志：是，系统短路标志：是", text)
        self.assertIn("单次读数不能判定故障仍在持续", text)

    def test_runtime_config_difference_is_not_a_read_error(self):
        text = self.output("changed")
        self.assertIn("与启动配置不同", text)
        self.assertIn("各项读取成功", text)

    def test_missing_device(self):
        self.assertIn("找不到 IP5389H 设备", self.output("missing"))

    def test_charge_poll_handles_phases_without_int_edges(self):
        self.assertIn("APP_TEST_PASS", self.output("charge-poll"))


if __name__ == "__main__":
    unittest.main()
