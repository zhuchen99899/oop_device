import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "elab_gpio_dtgen.py"
SPEC = importlib.util.spec_from_file_location("elab_gpio_dtgen", SCRIPT)
assert SPEC is not None and SPEC.loader is not None
dtgen = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = dtgen
SPEC.loader.exec_module(dtgen)


class GpioDtgenTest(unittest.TestCase):
    def parse(self, text: str):
        source = Path("test.dts")
        root = dtgen.Parser(dtgen.tokenize(text, source), source).parse()
        bindings = dtgen._load_bindings(SCRIPT.parents[1] / "bindings")
        return dtgen.build_model(root, bindings, source)

    def test_controller_and_spec_are_lowered(self):
        (controllers, specs, leds, power_domains, pwm_controllers,
         pwm_specs, lights, buttons, _buses, _chips) = self.parse(
            """
            /dts-v1/;
            / {
                gpioe: gpio-controller {
                    compatible = "st,stm32f1-gpio";
                    ngpios = <16>;
                };
                led: pin {
                    compatible = "elab,gpio-pin";
                    gpio = <&gpioe 5>;
                    active-low;
                    drive = "open-drain";
                    bias = "pull-up";
                    slew-rate = "medium";
                };
            };
            """
        )
        self.assertEqual(controllers[0].c_id, "board_gpioe")
        self.assertEqual(specs[0].controller, "board_gpioe")
        self.assertEqual(specs[0].pin, 5)
        self.assertEqual(specs[0].active, "LOW")
        self.assertEqual(specs[0].drive, "OPEN_DRAIN")
        self.assertEqual(leds, [])
        self.assertEqual(power_domains, [])
        self.assertEqual(pwm_controllers, [])
        self.assertEqual(pwm_specs, [])
        self.assertEqual(lights, [])
        self.assertEqual(buttons, [])

    def test_n32wb03x_led_is_lowered(self):
        (controllers, specs, leds, power_domains, pwm_controllers,
         pwm_specs, lights, buttons, _buses, _chips) = self.parse(
            """
            /dts-v1/;
            / {
                gpioa: gpio-controller {
                    compatible = "nationstech,n32wb03x-gpio";
                    ngpios = <7>;
                    sleep-analog-mask = <0x003f>;
                };
                led2: led {
                    compatible = "elab,led";
                    label = "led2";
                    gpio = <&gpioa 6>;
                    default-state = "on";
                };
            };
            """
        )
        self.assertEqual(controllers[0].c_port, "GPIOA")
        self.assertEqual(controllers[0].sleep_analog_mask, 0x003F)
        self.assertEqual(specs[0].label, "board_led2_gpio")
        self.assertEqual(specs[0].pin, 6)
        self.assertEqual(leds[0].c_id, "board_led2")
        self.assertEqual(leds[0].gpio_spec, "board_led2_gpio")
        self.assertEqual(leds[0].default_state, "ON")

    def test_led_default_state_defaults_to_off(self):
        (controllers, specs, leds, power_domains, pwm_controllers,
         pwm_specs, lights, buttons, _buses, _chips) = self.parse(
            """
            /dts-v1/;
            / {
                gpioa: gpio-controller {
                    compatible = "nationstech,n32wb03x-gpio";
                    ngpios = <7>;
                };
                led1: led {
                    compatible = "elab,led";
                    gpio = <&gpioa 0>;
                };
            };
            """
        )
        self.assertEqual(leds[0].default_state, "OFF")

    def test_n32_pwm_lights_are_lowered(self):
        model = self.parse(
            """
            /dts-v1/;
            / {
                gpiob: gpio-controller {
                    compatible = "nationstech,n32wb03x-gpio";
                    ngpios = <14>;
                };
                pwm_tim3: pwm-controller {
                    compatible = "nationstech,n32wb03x-pwm";
                    timer = <3>;
                };
                light1: light {
                    compatible = "elab,pwm-light";
                    pwm = <&pwm_tim3 1>;
                    gpio = <&gpiob 4>;
                    period-ns = <PWM_HZ(32000)>;
                    default-state = "off";
                    default-brightness = <80>;
                };
            };
            """
        )
        pwm_controllers, pwm_specs, lights = model[4:7]
        self.assertEqual(pwm_controllers[0].c_timer, "TIM3")
        self.assertEqual(pwm_specs[0].channel, 1)
        self.assertEqual(pwm_specs[0].period_ns, 31250)
        self.assertEqual(pwm_specs[0].c_alternate, "GPIO_AF2_TIM3")
        self.assertEqual(lights[0].default_brightness, 80)

    def test_gpio_power_domain_is_linked_to_light(self):
        model = self.parse(
            """
            /dts-v1/;
            / {
                gpiob: gpio-controller {
                    compatible = "nationstech,n32wb03x-gpio";
                    ngpios = <14>;
                };
                supply: power-domain {
                    compatible = "elab,gpio-power-domain";
                    label = "light_supply";
                    gpio = <&gpiob 10>;
                    startup-delay-ms = <2>;
                };
                pwm_tim3: pwm-controller {
                    compatible = "nationstech,n32wb03x-pwm";
                    timer = <3>;
                };
                light1: light {
                    compatible = "elab,pwm-light";
                    pwm = <&pwm_tim3 1>;
                    power-domains = <&supply>;
                    gpio = <&gpiob 4>;
                    period-ns = <PWM_HZ(1000)>;
                };
            };
            """
        )
        self.assertEqual(model[3][0].name, "light_supply")
        self.assertEqual(model[3][0].startup_delay_ms, 2)
        self.assertEqual(model[6][0].power_domain, "light_supply")

        order = dtgen._device_topological_order(*model)
        self.assertEqual(
            order, ["gpiob", "light_supply", "pwm_tim3", "light1"]
        )
        generated = dtgen.generate_header(*model, Path("test.dts"))
        self.assertIn("#define ELAB_DT_DEVICE_ORDER_COUNT 4U", generated)
        self.assertLess(generated.index('F("gpiob")'),
                        generated.index('F("light_supply")'))
        self.assertLess(generated.index('F("pwm_tim3")'),
                        generated.index('F("light1")'))
        self.assertLess(generated.index('F("light_supply")'),
                        generated.index('F("light1")'))

    def test_pwm_period_macros_are_lowered_to_nanoseconds(self):
        source = Path("test.dts")
        root = dtgen.Parser(
            dtgen.tokenize(
                """
                /dts-v1/;
                / {
                    hz: values { value = <PWM_HZ(32000)>; };
                    ns: values { value = <PWM_NSEC(25000)>; };
                };
                """,
                source,
            ),
            source,
        ).parse()
        self.assertEqual(root.children[0].properties["value"], (31250,))
        self.assertEqual(root.children[1].properties["value"], (25000,))

    def test_zero_pwm_frequency_is_rejected(self):
        source = Path("test.dts")
        with self.assertRaisesRegex(dtgen.DtError, "frequency must be positive"):
            dtgen.Parser(
                dtgen.tokenize(
                    "/dts-v1/; / { n: values { value = <PWM_HZ(0)>; }; };",
                    source,
                ),
                source,
            ).parse()

    def test_invalid_n32_pwm_pin_route_is_rejected(self):
        text = """
        /dts-v1/;
        / {
            gpiob: gpio-controller {
                compatible = "nationstech,n32wb03x-gpio";
                ngpios = <14>;
            };
            pwm_tim3: pwm-controller {
                compatible = "nationstech,n32wb03x-pwm";
                timer = <3>;
            };
            light1: light {
                compatible = "elab,pwm-light";
                pwm = <&pwm_tim3 1>;
                gpio = <&gpiob 5>;
                period-ns = <31250>;
            };
        };
        """
        with self.assertRaisesRegex(dtgen.DtError, "must use &gpiob pin 4"):
            self.parse(text)

    def test_n32_pb0_is_tim1_ch1_normal_not_complementary(self):
        normal = """
        /dts-v1/;
        / {
            gpiob: gpio-controller {
                compatible = "nationstech,n32wb03x-gpio";
                ngpios = <14>;
            };
            pwm_tim1: pwm-controller {
                compatible = "nationstech,n32wb03x-pwm";
                timer = <1>;
            };
            light4: light {
                compatible = "elab,pwm-light";
                pwm = <&pwm_tim1 1>;
                gpio = <&gpiob 0>;
                period-ns = <PWM_HZ(1000)>;
                output = "normal";
            };
        };
        """
        model = self.parse(normal)
        self.assertEqual(model[5][0].output, "NORMAL")

        complementary = normal.replace(
            'output = "normal";', 'output = "complementary";'
        )
        with self.assertRaisesRegex(dtgen.DtError, "complementary must use unsupported"):
            self.parse(complementary)

    def test_duplicate_physical_pin_is_rejected(self):
        text = """
        /dts-v1/;
        / {
            gpioe: gpio-controller {
                compatible = "st,stm32f1-gpio";
                ngpios = <16>;
            };
            first: pin-a {
                compatible = "elab,gpio-pin";
                gpio = <&gpioe 5>;
            };
            second: pin-b {
                compatible = "elab,gpio-pin";
                gpio = <&gpioe 5>;
            };
        };
        """
        with self.assertRaisesRegex(dtgen.DtError, "described twice"):
            self.parse(text)

    def test_n32_interrupt_wakeup_button_is_lowered(self):
        model = self.parse(
            """
            /dts-v1/;
            / {
                gpiob: gpio-controller {
                    compatible = "nationstech,n32wb03x-gpio";
                    ngpios = <14>;
                    sleep-analog-mask = <0x1b08>;
                };
                power_button: button {
                    compatible = "elab,gpio-button";
                    label = "power_button";
                    gpio = <&gpiob 13>;
                    active-low;
                    bias = "pull-up";
                    mode = "interrupt";
                    code = <1>;
                    debounce-interval-ms = <30>;
                    poll-interval-ms = <10>;
                    long-press-ms = <2000>;
                    double-click-ms = <0>;
                    wakeup-source;
                };
            };
            """
        )
        button = model[7][0]
        self.assertEqual(button.gpio_spec, "board_power_button_gpio")
        self.assertEqual(button.mode, "INTERRUPT")
        self.assertEqual(button.c_exti_line, "EXTI_LINE7")
        self.assertEqual(button.c_irqn, "EXTI4_12_IRQn")
        self.assertTrue(button.wakeup_source)
        generated = dtgen.generate_header(*model, Path("test.dts"))
        self.assertNotIn("GPIO_PIN_SOURCE13", generated)
        self.assertNotIn("EXTI_LINE7", generated)

    def test_polling_button_cannot_be_wakeup_source(self):
        text = """
        /dts-v1/;
        / {
            gpiob: gpio-controller {
                compatible = "nationstech,n32wb03x-gpio";
                ngpios = <14>;
            };
            key: button {
                compatible = "elab,gpio-button";
                gpio = <&gpiob 12>;
                mode = "poll";
                code = <2>;
                debounce-interval-ms = <30>;
                poll-interval-ms = <10>;
                long-press-ms = <1000>;
                double-click-ms = <0>;
                wakeup-source;
            };
        };
        """
        with self.assertRaisesRegex(dtgen.DtError, "must use interrupt mode"):
            self.parse(text)

    def test_controller_register_address_is_not_supported(self):
        text = """
        /dts-v1/;
        / {
            gpioe: gpio-controller {
                compatible = "st,stm32f1-gpio";
                reg = <0x40011800>;
                ngpios = <16>;
            };
        };
        """
        with self.assertRaisesRegex(dtgen.DtError, "unsupported property 'reg'"):
            self.parse(text)

    def test_cli_check_detects_stale_output(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            dts = root / "board.dts"
            output = root / "board_gpio_dt.h"
            dts.write_text(
                """
                /dts-v1/;
                / {
                    gpioa: gpio-controller {
                        compatible = "st,stm32f1-gpio";
                        ngpios = <16>;
                    };
                };
                """,
                encoding="utf-8",
            )
            self.assertEqual(dtgen.main([str(dts), "-o", str(output)]), 0)
            self.assertEqual(
                dtgen.main([str(dts), "-o", str(output), "--check"]), 0
            )
            output.write_text("stale", encoding="utf-8")
            self.assertEqual(
                dtgen.main([str(dts), "-o", str(output), "--check"]), 1
            )

    def board_text(self):
        return (SCRIPT.parents[5] / "dts" / "n32wb031_xled.dts").read_text(encoding="utf-8")

    def test_ip5389h_board_pins_profile_and_dependency_order(self):
        model = self.parse(self.board_text())
        buses, chips = model[8:]
        self.assertEqual((buses[0].name, buses[0].clock), ("i2c_ip", 100000))
        pins = {s.label: (s.controller, s.pin) for s in model[1]}
        self.assertEqual(pins[buses[0].scl], ("board_gpiob", 6))
        self.assertEqual(pins[buses[0].sda], ("board_gpiob", 3))
        self.assertEqual(pins[chips[0].int_gpio], ("board_gpiob", 11))
        self.assertEqual(pins[model[3][0].gpio_spec], ("board_gpioa", 1))
        self.assertEqual(chips[0].address, 0x75)
        self.assertEqual(chips[0].init[0::3], (8, 13, 7, 33, 14, 0, 12, 45))
        self.assertEqual(chips[0].init[2::3], (45, 60, 9, 9, 11, 53, 160, 0))
        order = dtgen._device_topological_order(*model)
        self.assertLess(order.index("gpiob"), order.index("i2c_ip"))
        self.assertLess(order.index("i2c_ip"), order.index("ip5389h.i2c"))
        self.assertLess(order.index("ip5389h.i2c"), order.index("ip5389h"))
        generated = dtgen.generate_header(*model, Path("test.dts"))
        self.assertIn("ELAB_DT_IP5389H_FOREACH", generated)
        self.assertIn("ELAB_DT_BOARD_IP5389H_INIT", generated)

    def test_ip5389h_rejects_8bit_address(self):
        with self.assertRaisesRegex(dtgen.DtError, "7-bit address"):
            self.parse(self.board_text().replace("reg = <0x75>", "reg = <0xea>"))

    def test_i2c_pin_ownership_conflict(self):
        with self.assertRaisesRegex(dtgen.DtError, "described twice"):
            self.parse(self.board_text().replace("scl-gpios = <&gpiob 6>",
                                                 "scl-gpios = <&gpiob 4>"))

    def test_int_exti_line_conflict(self):
        with self.assertRaisesRegex(dtgen.DtError, "INT shares EXTI_LINE1"):
            self.parse(self.board_text().replace("int-gpios = <&gpiob 11>",
                                                 "int-gpios = <&gpioa 2>"))

    def test_int_wakeup_cannot_be_analog_during_sleep(self):
        with self.assertRaisesRegex(dtgen.DtError, "wakeup INT is in sleep-analog-mask"):
            self.parse(self.board_text().replace("<0x3380>", "<0x3b80>"))

    def test_invalid_profile_and_timing(self):
        for old, new in [("0x08 0xff 0x2d", "0x30 0xff 0x2d"),
                         ("0x08 0xff 0x2d", "0x08 0x01 0x2d"),
                         ("wakeup-delay-ms = <110>", "wakeup-delay-ms = <99>"),
                         ("clock-frequency = <100000>", "clock-frequency = <400000>")]:
            with self.subTest(old=old), self.assertRaises(dtgen.DtError):
                self.parse(self.board_text().replace(old, new))

    def test_disabled_parent_disables_children(self):
        model = self.parse('''/dts-v1/; / {
            gpioa: controller { compatible = "nationstech,n32wb03x-gpio"; ngpios = <7>; };
            disabled-parent { status = "disabled";
                chip: chip { compatible = "injoinic,ip5389h"; };
            };
        };''')
        self.assertEqual(model[9], [])


if __name__ == "__main__":
    unittest.main()
