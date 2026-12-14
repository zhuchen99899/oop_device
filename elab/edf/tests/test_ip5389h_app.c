/* Reuse the real-driver test's RTOS/GPIO/register fixture. */
#define main edf_host_suite
#include "test_i2c_ip5389h.c"
#undef main
#include "../../../../app/ip5389h_app.h"
#include "../../../../app/power_button_app.h"
#include "../../common/elab_log.h"

static unsigned log_count;
static unsigned charge_samples;
static bool last_charging;
static const char *last_stage;
osThreadId_t osThreadNew(void (*function)(void *), void *argument,
                         const osThreadAttr_t *attribute)
{ (void)function; (void)argument; (void)attribute; return NULL; }
uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout)
{ (void)flags; (void)options; (void)timeout; return osFlagsError; }
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags)
{ (void)thread; return flags; }
void power_button_app_charge_status(bool charging, const char *stage)
{
    charge_samples++;
    last_charging = charging;
    last_stage = stage;
}
extern void (*host_ip_poll)(void);
void ip5389h_app_host_bind_device(void);
uint32_t elab_time_ms(void) { return now; }
static int32_t capture_log(const char *buffer, uint16_t size, void *context)
{
    (void)context;
    /* Exercise the real 256-byte logger backend; records must be complete
     * individual lines, not fragments or embedded multiline printf blocks. */
    assert(size > 2U && size < 256U);
    assert(buffer[size-2U] == '\r' && buffer[size-1U] == '\n');
    assert(memchr(buffer, '\r', size-2U) == NULL);
    log_count++;
    return (int32_t)fwrite(buffer, 1U, size, stdout);
}

int main(int argc, char **argv)
{
    char *command[] = {"ip5389_status"};
    char *diag_command[] = {"ip5389_diag"};
    int expected = ELAB_OK;
    assert(argc == 2);
    setup();
    elab_log_set_output(capture_log, NULL);
    power_ic.super.attr.name = "ip5389h";
    assert(elab_ip5389h_initialize(&power_ic.super) == ELAB_OK);
    if (strcmp(argv[1], "missing") == 0) device_count = 0;
    ip5389h_app_host_bind_device();
    regs[0x30] = 75; regs[0x31] = 0x22; regs[0x33] = 0x80;
    if (strcmp(argv[1], "timeout") == 0)
    { transfer_error = ELAB_ERR_TIMEOUT; expected = ELAB_ERR_TIMEOUT; }
    else if (strcmp(argv[1], "invalid-soc") == 0)
    { regs[0x30] = 255; expected = ELAB_ERR_IO; }
    else if (strcmp(argv[1], "full") == 0) regs[0x31] = 0x25;
    else if (strcmp(argv[1], "fault") == 0) regs[0x38] = 0x30;
    else if (strcmp(argv[1], "changed") == 0) regs[0x00] = 0x37;
    else if (strcmp(argv[1], "missing") == 0)
    { expected = ELAB_ERR_INVALID; }
    else if (strcmp(argv[1], "charge-poll") == 0)
    {
        unsigned writes = write_count;
        unsigned before = transfers;
        power_ic.int_high = false;
        host_ip_poll();
        assert(charge_samples == 1U && last_charging);
        assert(transfers == before + 1U);
        assert(irq_flags == ELAB_GPIO_INT_DISABLED);

        /* A failed read cannot publish a new state. */
        transfer_error = ELAB_ERR_TIMEOUT;
        host_ip_poll();
        assert(charge_samples == 1U && last_charging);
        transfer_error = 0;

        regs[0x31] = 0x15;
        host_ip_poll();
        assert(charge_samples == 2U && !last_charging);
        assert(strcmp(last_stage, "已充满") == 0);

        regs[0x31] = 0x23;
        host_ip_poll();
        assert(charge_samples == 3U && last_charging);
        assert(strcmp(last_stage, "恒压充电") == 0);

        regs[0x31] = 0x88;
        power_ic.int_high = true;
        host_ip_poll();
        assert(charge_samples == 4U && !last_charging);
        assert(power_ic.edge_sequence == 0U && write_count == writes);
    }
    else assert(strcmp(argv[1], "healthy") == 0);
    unsigned count = write_count;
    unsigned diag_transfers = transfers;
    assert(ip5389h_diag_command(1, diag_command) ==
           (strcmp(argv[1], "missing") == 0 ? ELAB_ERR_INVALID : ELAB_OK));
    assert(transfers == diag_transfers); /* Diagnostics must not touch I2C. */
    assert(ip5389h_status_command(1, command) == expected);
    assert(write_count == count); /* Query must never write/clear registers. */
    assert(log_count != 0U);
    assert_released();
    puts("APP_TEST_PASS");
    return 0;
}
