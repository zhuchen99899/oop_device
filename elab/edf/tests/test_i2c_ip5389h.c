#include <assert.h>
#include <stdio.h>
#include "../normal/elab_i2c_gpio.h"
#include "../user/lab_ip5389h.h"
#include "../../../../dts/generated/board_gpio_dt.h"

typedef struct { bool held; } MockMutex;
static MockMutex mutexes[64];
static unsigned mutex_count;
static uint32_t now, acquire_delay;
static bool auto_tick, fail_alloc;
static elab_device_t *devices[32];
static unsigned device_count;
osMutexId_t osMutexNew(const osMutexAttr_t *attr)
{ (void)attr; assert(mutex_count < 64); return &mutexes[mutex_count++]; }
osStatus_t osMutexAcquire(osMutexId_t mutex, uint32_t timeout)
{
    MockMutex *m = mutex;
    now += acquire_delay; acquire_delay = 0;
    if (m->held) { if (timeout != osWaitForever) now += timeout; return osErrorTimeout; }
    m->held = true; return osOK;
}
osStatus_t osMutexRelease(osMutexId_t mutex)
{ MockMutex *m = mutex; assert(m->held); m->held = false; return osOK; }
uint32_t osKernelGetTickCount(void) { uint32_t t = now; if (auto_tick) now++; return t; }
uint32_t osKernelGetTickFreq(void) { return 1000U; }
osStatus_t osDelay(uint32_t t) { now += t; return osOK; }
void *elab_malloc(uint32_t size) { return fail_alloc ? NULL : malloc(size); }
void elab_free(void *p) { free(p); }
void elab_device_register(elab_device_t *dev, elab_device_attr_t *attr)
{
    assert(device_count < 32); dev->attr = *attr;
    dev->pm_state = ELAB_DEVICE_PM_ACTIVE; dev->mutex = osMutexNew(NULL);
    devices[device_count++] = dev;
}
elab_device_t *elab_device_find(const char *name)
{
    for (unsigned i=0; i<device_count; ++i)
        if (strcmp(name, devices[i]->attr.name)==0) return devices[i];
    return NULL;
}
elab_err_t elab_device_add_dependency(elab_device_t *dev, elab_device_t *provider)
{
    for (unsigned i=0; i<dev->dependency_count; ++i)
        if (dev->dependencies[i]==provider) return ELAB_OK;
    assert(dev->dependency_count < ELAB_DEVICE_DEPENDENCY_MAX);
    dev->dependencies[dev->dependency_count++] = provider; return ELAB_OK;
}
void elab_device_set_pm_ops(elab_device_t *d, const elab_device_pm_ops_t *pm) { d->pm_ops=pm; }
void elab_device_pm_wakeup_set_capable(elab_device_t *d, bool x) { d->wakeup_capable=x; }
bool elab_device_pm_wakeup_enable(elab_device_t *d, bool x) { d->wakeup_enabled=x; return x; }

static bool line[32], forced_scl_low;
static elab_gpio_flags_t pin_flags[32];
static elab_gpio_int_flags_t irq_flags;
static bool read_script[128];
static unsigned read_count, read_index, starts, stops, clocks;
static bool sent_bits[256];
static bool waveform;
elab_err_t elab_gpio_pin_configure_spec(const elab_gpio_spec_t *s, elab_gpio_flags_t flags)
{
    pin_flags[s->pin]=flags;
    if (flags & ELAB_GPIO_OUTPUT) line[s->pin]=(flags & ELAB_GPIO_OUTPUT_INIT_HIGH)!=0;
    return ELAB_OK;
}
elab_err_t elab_gpio_pin_set_raw_spec(const elab_gpio_spec_t *s, bool high)
{
    if (waveform && s->pin==3 && line[6] && line[3]!=high)
    { if (high) stops++; else starts++; }
    if (waveform && s->pin==6 && !line[6] && high)
    { assert(clocks < 256); sent_bits[clocks++]=line[3]; }
    line[s->pin]=high; return ELAB_OK;
}
elab_err_t elab_gpio_pin_get_raw_spec(const elab_gpio_spec_t *s, bool *high)
{
    if (s->pin==6 && forced_scl_low) *high=false;
    else if (waveform && s->pin==3 && read_index<read_count) *high=read_script[read_index++];
    else *high=line[s->pin];
    return ELAB_OK;
}
elab_err_t elab_gpio_pin_interrupt_configure_spec(const elab_gpio_spec_t *s, elab_gpio_int_flags_t f)
{ (void)s; irq_flags=f; return ELAB_OK; }
void elab_gpio_init_callback(elab_gpio_callback_t *cb, elab_gpio_callback_handler_t handler,
                             uint32_t mask, void *data)
{ cb->handler=handler; cb->pin_mask=mask; cb->user_data=data; }
elab_err_t elab_gpio_add_callback_spec(const elab_gpio_spec_t *s, elab_gpio_callback_t *cb)
{ cb->controller=s->controller; return ELAB_OK; }
static void delay_us(uint32_t us) { (void)us; }

static elab_i2c_bus_t fake_bus;
static elab_i2c_t endpoint;
static elab_ip5389h_t power_ic;
static uint8_t regs[256], writes[64][2];
static unsigned write_count, transfers, read_failures;
static int transfer_error;
static bool partial_result, fail_readback, check_pm_busy;
static elab_err_t config_error;
static unsigned rollover_reads;
static bool rollover;
static elab_err_t fake_config(elab_i2c_bus_t *b, const elab_i2c_bus_config_t *cfg)
{ (void)b; assert(cfg->clock==100000U); return config_error; }
static int32_t fake_transfer(elab_i2c_bus_t *b, uint16_t addr,
                             elab_i2c_msg_t *msgs, uint32_t num, uint32_t timeout)
{
    (void)b; assert(addr==0x75 && timeout>0 && timeout<=20); transfers++;
    if (transfer_error) return transfer_error;
    if (partial_result) return 0;
    if (check_pm_busy)
    { assert(power_ic.super.pm_ops->suspend(&power_ic.super)==ELAB_ERR_BUSY); }
    if (num==2)
    {
        assert(msgs[0].write && msgs[0].len==1);
        assert(!msgs[1].write && msgs[1].len==1);
        if (read_failures) { read_failures--; return ELAB_ERR_IO; }
        uint8_t reg=msgs[0].buffer[0];
        uint8_t value=regs[reg];
        if (rollover && reg==0x51) { value=rollover_reads++==0 ? 0x10 : 0x11; }
        msgs[1].buffer[0]=fail_readback ? (uint8_t)~value : value;
    }
    else
    {
        assert(num==1 && msgs[0].write && msgs[0].len==2);
        uint8_t reg=msgs[0].buffer[0], value=msgs[0].buffer[1];
        assert(write_count < 64); writes[write_count][0]=reg; writes[write_count++][1]=value;
        regs[reg]=value;
    }
    return (int32_t)num;
}
static elab_err_t fake_recover(elab_i2c_bus_t *b, uint32_t timeout)
{ (void)b; assert(timeout>0); return ELAB_OK; }
#define INIT_ROW(r,m,v) {r,m,v},
static const elab_ip5389h_reg_setting_t profile[]={ELAB_DT_BOARD_IP5389H_INIT(INIT_ROW)};
#undef INIT_ROW
static elab_gpio_controller_t gpio;
static const elab_gpio_spec_t scl={&gpio,6,ELAB_GPIO_OPEN_DRAIN};
static const elab_gpio_spec_t sda={&gpio,3,ELAB_GPIO_OPEN_DRAIN};
static const elab_gpio_spec_t irq={&gpio,11,0};
static void setup(void)
{
    static const elab_i2c_bus_ops_t ops={fake_transfer,fake_config,fake_recover};
    elab_i2c_config_t cfg={100000,false,0x75};
    elab_ip5389h_config_t pcfg={profile,8,110,20,3,true};
    memset(&fake_bus,0,sizeof(fake_bus)); memset(&endpoint,0,sizeof(endpoint));
    memset(&power_ic,0,sizeof(power_ic)); memset(&gpio,0,sizeof(gpio));
    memset(mutexes,0,sizeof(mutexes)); memset(regs,0,sizeof(regs));
    memset(line,1,sizeof(line));
    device_count=mutex_count=now=acquire_delay=write_count=transfers=read_failures=0;
    transfer_error=0; partial_result=fail_readback=check_pm_busy=auto_tick=fail_alloc=false;
    config_error=ELAB_OK; waveform=forced_scl_low=rollover=false; rollover_reads=0;
    assert(elab_i2c_bus_register(&fake_bus,"bus",&ops,NULL)==ELAB_OK);
    assert(elab_i2c_register(&endpoint,"chip.i2c","bus",cfg)==ELAB_OK);
    assert(elab_ip5389h_register(&power_ic,"chip",&endpoint.super,&irq,&pcfg)==ELAB_OK);
}
static void assert_released(void)
{
    assert(pin_flags[11]==ELAB_GPIO_INPUT);
    assert(irq_flags==ELAB_GPIO_INT_DISABLED);
    assert(!((MockMutex *)power_ic.mutex)->held);
    assert(!((MockMutex *)fake_bus.mutex)->held);
}
static void test_profile_and_release(void)
{
    setup();
    static const uint8_t expected[][2]={{8,45},{13,60},{7,9},{33,9},{14,11},{0,53},{12,160},{45,0}};
    assert(elab_ip5389h_initialize(&power_ic.super)==ELAB_OK);
    assert(power_ic.initialized && write_count==8 && now>=110);
    assert(memcmp(writes,expected,sizeof(expected))==0);
    assert_released();
    assert(endpoint.super.dependencies[0]==&fake_bus.super);
    assert(power_ic.super.dependencies[0]==&endpoint.super);
    setup(); fail_readback=true;
    assert(elab_ip5389h_initialize(&power_ic.super)==ELAB_ERR_IO);
    assert(!power_ic.initialized && write_count==1);
    assert_released();
}
static void test_failures_and_atomic_updates(void)
{
    uint8_t value=0x5a;
    setup(); transfer_error=ELAB_ERR_IO;
    assert(elab_ip5389h_read_reg(&power_ic.super,0x31,&value)==ELAB_ERR_IO);
    assert(value==0x5a && transfers==3); assert_released();
    setup(); transfer_error=ELAB_ERR_TIMEOUT;
    assert(elab_ip5389h_write_reg(&power_ic.super,0,0x35)==ELAB_ERR_TIMEOUT);
    assert(transfers==1); assert_released();
    setup(); read_failures=2; regs[0x31]=0x67;
    assert(elab_ip5389h_read_reg(&power_ic.super,0x31,&value)==ELAB_OK && value==0x67);
    assert(transfers==3); assert_released();
    setup(); partial_result=true;
    assert(elab_i2c_read_memory(&endpoint.super,0x31,&value,1,20)==ELAB_ERR_IO);
    setup(); regs[0]=0xb5;
    assert(elab_ip5389h_set_enabled(&power_ic.super,true,true)==ELAB_OK && regs[0]==0xb7);
    assert(elab_ip5389h_set_port_power(&power_ic.super,2,30,30)==ELAB_OK && regs[0x21]==0x12);
    regs[0x2d]=0xff;
    assert(elab_ip5389h_set_trickle_current(&power_ic.super,100)==ELAB_OK && regs[0x2d]==0x0c);
    assert(elab_ip5389h_set_charge_voltage(&power_ic.super,4200)==ELAB_OK && regs[0x0d]==0x3c);
    assert(elab_ip5389h_set_charge_voltage(&power_ic.super,4201)==ELAB_ERR_INVALID);
    assert(elab_ip5389h_write_reg(&power_ic.super,0x30,0)==ELAB_ERR_INVALID);
    assert_released();
}
static void test_budget_and_pm(void)
{
    uint8_t data=0;
    setup();
    line[11]=false;
    assert(power_ic.super.pm_ops->suspend(&power_ic.super)==ELAB_OK);
    assert(power_ic.irq_armed && irq_flags==ELAB_GPIO_INT_EDGE_RISING);
    line[11]=true;
    power_ic.int_callback.handler(&gpio,&power_ic.int_callback,1UL<<11);
    assert(power_ic.edge_sequence==1U && power_ic.int_high);
    assert(!power_ic.irq_armed && irq_flags==ELAB_GPIO_INT_DISABLED);
    assert(!elab_ip5389h_prepare_sleep(&power_ic));
    assert(power_ic.super.pm_ops->resume(&power_ic.super)==ELAB_OK);
    assert_released();
    setup(); acquire_delay=20;
    assert(elab_i2c_read_memory(&endpoint.super,0,&data,1,20)==ELAB_ERR_TIMEOUT);
    assert(transfers==0 && !((MockMutex *)fake_bus.mutex)->held);
    setup(); config_error=ELAB_ERR_IO;
    assert(elab_i2c_read_memory(&endpoint.super,0,&data,1,20)==ELAB_ERR_IO);
    assert(!((MockMutex *)fake_bus.mutex)->held);
    setup(); fake_bus.super.pm_state=ELAB_DEVICE_PM_SUSPENDED;
    assert(elab_i2c_read_memory(&endpoint.super,0,&data,1,20)==ELAB_ERR_BUSY);
    setup(); check_pm_busy=true;
    assert(elab_ip5389h_read_reg(&power_ic.super,0,&data)==ELAB_OK);
    assert_released();
    assert(power_ic.super.pm_ops->suspend(&power_ic.super)==ELAB_OK);
    assert(irq_flags==ELAB_GPIO_INT_EDGE_RISING);
    assert(elab_ip5389h_prepare_sleep(&power_ic));
    line[11]=false;
    assert(!elab_ip5389h_prepare_sleep(&power_ic));
    assert(elab_ip5389h_read_reg(&power_ic.super,0,&data)==ELAB_ERR_BUSY);
    unsigned before=transfers;
    assert(power_ic.super.pm_ops->resume(&power_ic.super)==ELAB_OK);
    assert(transfers==before && !power_ic.suspended); /* resume never writes IC */
    assert_released();
    setup(); fail_alloc=true;
    assert(elab_i2c_write_memory(&endpoint.super,0,&data,1,20)==ELAB_ERR_NO_MEMORY);
    assert(elab_i2c_read_memory(&endpoint.super,0,&data,1,0)==ELAB_ERR_INVALID);
    assert(elab_i2c_read_memory(&endpoint.super,0,&data,1,osWaitForever)==ELAB_ERR_INVALID);
    setup(); now=UINT32_MAX-5U; acquire_delay=10U;
    assert(elab_i2c_read_memory(&endpoint.super,0,&data,1,20)==ELAB_OK);
    setup(); now=UINT32_MAX-5U; acquire_delay=21U;
    assert(elab_i2c_read_memory(&endpoint.super,0,&data,1,20)==ELAB_ERR_TIMEOUT);
    setup();
    assert(osMutexAcquire(power_ic.mutex,0)==osOK);
    assert(elab_ip5389h_read_reg(&power_ic.super,0,&data)==ELAB_ERR_TIMEOUT);
    assert(((MockMutex *)power_ic.mutex)->held); /* no release of another owner */
    assert(osMutexRelease(power_ic.mutex)==osOK);
}
static void test_status_and_adc(void)
{
    elab_ip5389h_status_t s;
    elab_ip5389h_measurements_t m;
    setup(); regs[0x30]=75; regs[0x31]=0x22; regs[0x33]=0x80;
    assert(elab_ip5389h_read_status(&power_ic.super,&s)==ELAB_OK);
    assert(s.charging && s.input_present && !s.full && s.soc_percent==75);
    regs[0x31]=0x25;
    assert(elab_ip5389h_read_status(&power_ic.super,&s)==ELAB_OK && s.full && !s.charging);
    regs[0x31]=0x24;
    assert(elab_ip5389h_read_status(&power_ic.super,&s)==ELAB_OK && !s.charging);
    regs[0x30]=255; memset(&s,0xa5,sizeof(s));
    elab_ip5389h_status_t old=s;
    assert(elab_ip5389h_read_status(&power_ic.super,&s)==ELAB_ERR_IO);
    assert(memcmp(&s,&old,sizeof(s))==0);
    regs[0x50]=0xe8; regs[0x51]=3; /* 1000 ADC units */
    regs[0x6e]=0xe8; regs[0x6f]=3;
    assert(elab_ip5389h_read_measurements(&power_ic.super,&m)==ELAB_OK);
    assert(m.battery_mv==2686 && m.battery_ma==1096);
    rollover=true; regs[0x50]=0x22;
    assert(elab_ip5389h_read_measurements(&power_ic.super,&m)==ELAB_OK);
    assert(rollover_reads==4);
    assert_released();
}
static uint8_t bits_at(unsigned offset)
{
    uint8_t x=0; for (unsigned i=0; i<8; ++i) x=(uint8_t)((x<<1)|sent_bits[offset+i]);
    return x;
}
static void test_gpio_waveform_and_stuck_clock(void)
{
    elab_i2c_gpio_t soft={0}; elab_i2c_t target={0};
    elab_i2c_config_t cfg={100000,false,0x75};
    uint8_t value=0;
    setup();
    assert(elab_i2c_gpio_register(&soft,"soft",&scl,&sda,delay_us)==ELAB_OK);
    assert(elab_i2c_register(&target,"target","soft",cfg)==ELAB_OK);
    waveform=true; starts=stops=clocks=read_index=0;
    /* Idle, three slave ACKs, then data 0xA5. */
    bool script[]={true,false,false,false,true,false,true,false,false,true,false,true};
    memcpy(read_script,script,sizeof(script)); read_count=sizeof(script)/sizeof(script[0]);
    assert(elab_i2c_read_memory(&target.super,0x31,&value,1,20)==ELAB_OK);
    assert(value==0xa5 && starts==2 && stops==1 && clocks==38);
    assert(bits_at(0)==0xea && bits_at(9)==0x31 && bits_at(19)==0xeb);
    assert(sent_bits[36]); /* final NACK */
    assert(line[3] && line[6] && read_index==read_count);
    /* SDA initially stuck, releases after the nine recovery clocks. */
    starts=stops=clocks=read_index=0; read_count=13;
    read_script[0]=false; read_script[1]=true;
    memcpy(&read_script[2],&script[1],sizeof(script)-sizeof(script[0]));
    assert(elab_i2c_read_memory(&target.super,0x31,&value,1,20)==ELAB_OK);
    assert(value==0xa5 && starts==2 && stops==2 && clocks==48);
    starts=stops=clocks=read_index=0; read_count=2;
    read_script[0]=false; read_script[1]=false;
    assert(elab_i2c_read_memory(&target.super,0,&value,1,20)==ELAB_ERR_BUS);
    assert(line[3] && line[6] && !((MockMutex *)soft.bus.mutex)->held);
    starts=stops=clocks=read_index=0; read_count=2;
    read_script[0]=true; read_script[1]=true; /* address NACK */
    assert(elab_i2c_read_memory(&target.super,0,&value,1,20)==ELAB_ERR_IO);
    assert(stops==1 && line[3] && line[6]);
    waveform=false; forced_scl_low=true; auto_tick=true;
    assert(elab_i2c_read_memory(&target.super,0,&value,1,20)==ELAB_ERR_TIMEOUT);
    assert(!((MockMutex *)soft.bus.mutex)->held && line[3] && line[6]);
    auto_tick=forced_scl_low=false;
    assert(osMutexAcquire(soft.bus.mutex,0)==osOK);
    assert(soft.bus.super.pm_ops->suspend(&soft.bus.super)==ELAB_ERR_BUSY);
    assert(osMutexRelease(soft.bus.mutex)==osOK);
    assert(soft.bus.super.pm_ops->suspend(&soft.bus.super)==ELAB_OK);
    assert(elab_i2c_read_memory(&target.super,0,&value,1,20)==ELAB_ERR_BUSY);
    assert(soft.bus.super.pm_ops->resume(&soft.bus.super)==ELAB_OK);
}
int main(void)
{
    test_profile_and_release(); test_failures_and_atomic_updates();
    test_budget_and_pm(); test_status_and_adc(); test_gpio_waveform_and_stuck_clock();
    puts("I2C/IP5389H host tests passed"); return 0;
}
