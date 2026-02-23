/*********************************************************************************************
    *   Filename        : app_main.c

    *   Description     :

    *   Copyright:(c)JIELI  2011-2019  @ , All Rights Reserved.
*********************************************************************************************/
#include "system/includes.h"
#include "app_config.h"
#include "app_action.h"
#include "app_main.h"
#include "update.h"
#include "update_loader_download.h"
#include "app_charge.h"
#include "app_power_manage.h"
#include "asm/charge.h"


#if TCFG_KWS_VOICE_RECOGNITION_ENABLE
#include "jl_kws/jl_kws_api.h"
#endif /* #if TCFG_KWS_VOICE_RECOGNITION_ENABLE */

#define LOG_TAG_CONST       APP
#define LOG_TAG             "[APP]"
//#define LOG_ERROR_ENABLE
//#define LOG_DEBUG_ENABLE
//#define LOG_INFO_ENABLE
/* #define LOG_DUMP_ENABLE */
//#define LOG_CLI_ENABLE
#include "debug.h"

/*任务列表   */
const struct task_info task_info_table[] = {
#if CONFIG_APP_FINDMY
    {"app_core",            1,     0,   640 * 2,   128  },
#else
    {"app_core",            1,     0,   640,   128  },
#endif

    {"sys_event",           7,     0,   256,   0    },
    {"btctrler",            4,     0,   512,   256  },
    {"btencry",             1,     0,   512,   128  },
    {"btstack",             3,     0,   768,   256   },
    {"systimer",		    7,	   0,   128,   0	},
    {"update",				1,	   0,   512,   0    },
    {"dw_update",		 	2,	   0,   256,   128  },
#if (RCSP_BTMATE_EN)
    {"rcsp_task",		    2,	   0,   640,	0},
#endif
#if(USER_UART_UPDATE_ENABLE)
    {"uart_update",	        1,	   0,   256,   128	},
#endif
#if (XM_MMA_EN)
    {"xm_mma",   		    2,	   0,   640,   256	},
#endif
    {"usb_msd",           	1,     0,   512,   128  },
#if TCFG_AUDIO_ENABLE
    {"audio_dec",           3,     0,   768,   128  },
    {"audio_enc",           4,     0,   512,   128  },
#endif/*TCFG_AUDIO_ENABLE*/
#if TCFG_KWS_VOICE_RECOGNITION_ENABLE
    {"kws",                 2,     0,   256,   64   },
#endif /* #if TCFG_KWS_VOICE_RECOGNITION_ENABLE */
#if (TUYA_DEMO_EN)
    {"user_deal",           2,     0,   512,   512  },//定义线程 tuya任务调度
#endif
#if (CONFIG_APP_HILINK)
    {"hilink_task",         2,     0,   1024,   0},//定义线程 hilink任务调度
#endif
    {0, 0},
};

APP_VAR app_var;

void app_var_init(void)
{
    app_var.play_poweron_tone = 1;

    app_var.auto_off_time =  TCFG_AUTO_SHUT_DOWN_TIME;
    app_var.warning_tone_v = 340;
    app_var.poweroff_tone_v = 330;
}

__attribute__((weak))
u8 get_charge_online_flag(void)
{
    return 0;
}

void clr_wdt(void);
void check_power_on_key(void)
{
#if TCFG_POWER_ON_NEED_KEY

    u32 delay_10ms_cnt = 0;
    while (1) {
        clr_wdt();
        os_time_dly(1);

        extern u8 get_power_on_status(void);
        if (get_power_on_status()) {
            log_info("+");
            delay_10ms_cnt++;
            if (delay_10ms_cnt > 70) {
                /* extern void set_key_poweron_flag(u8 flag); */
                /* set_key_poweron_flag(1); */
                return;
            }
        } else {
            log_info("-");
            delay_10ms_cnt = 0;
            log_info("enter softpoweroff\n");
            power_set_soft_poweroff();
        }
    }
#endif
}

AT_VOLATILE_RAM_CODE
void delay_us_by_nop(u32 usec)
{
    u32 sys = clk_get("sys");
    u32 cnt, div;
    if(usec == 1)     {  div = 30;}
    else if(usec == 2){  div = 12;}
    else if(usec == 3){  div = 8; }
    else if(usec < 10){  div = 6; }
    else              {  div = 5; }
    cnt = usec * (sys / 1000000L / div);
    while(cnt--){ asm volatile("nop"); }
}

// BCD to 7-segment lookup (Common Cathode)
// If display is Common Anode, use ~ (bitwise NOT) on these values
// Standard A=bit0, B=bit1, C=bit2, D=bit3, E=bit4, F=bit5, G=bit6
const unsigned char segment_table[] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

const int seg_pins[] = {IO_PORT_DM, IO_PORTB_05, IO_PORT_DP, IO_PORTB_06,
                        IO_PORTA_03, IO_PORTA_05, IO_PORTB_07};
const int dig_pins[] = {IO_PORTB_04, IO_PORTC_04, IO_PORTC_05, IO_PORTA_00};

void led_gpio_init() {
//    usb_iomode(1); gpio_set_hd(IO_PORT_DM,1); gpio_set_hd(IO_PORT_DP,1);

    // 1. SEGMENTS (A-G)
    int segs[] = {IO_PORT_DM, IO_PORTB_05, IO_PORT_DP, IO_PORTB_06, IO_PORTA_03, IO_PORTA_05, IO_PORTB_07};
    for (int i = 0; i < 7; i++) {
        gpio_set_die(segs[i], 1);    // Digital Enable
        gpio_set_hd(segs[i], 1);     // High Drive ON
        gpio_set_pull_up(segs[i], 0); // No pull-up
        gpio_set_pull_down(segs[i], 0);// No pull-down
        gpio_direction_output(segs[i], 1); // Default HIGH (OFF for Anode)
    }

    // 2. DIGITS (1-4)
    int digs[] = {IO_PORTB_04, IO_PORTC_04, IO_PORTC_05, IO_PORTA_00};
    for (int i = 0; i < 4; i++) {
        gpio_set_die(digs[i], 1);
        gpio_set_hd(digs[i], 1);
        gpio_direction_output(digs[i], 0); // Default LOW (OFF for Anode)
    }

    int pins[] = {IO_PORTC_04, IO_PORTC_05, IO_PORT_DM, IO_PORT_DP};
    for(int i=0; i<4; i++) {
        gpio_set_die(pins[i], 1);      // Digital enable
        gpio_set_hd(pins[i], 1);       // High drive
        gpio_set_pull_up(pins[i], 0);   // Clear pulls
        gpio_set_pull_down(pins[i], 0);
        gpio_direction_output(pins[i], 0); // Start LOW
    }

    //gpio_set_pull_up(IO_PORTC_04, 1);
    //gpio_set_pull_up(IO_PORTC_05, 1);

}

void display_refresh(unsigned char *digits) {
    for (int i = 0; i < 4; i++) {
        // Clear all digits (LOW = OFF for Anode)
        gpio_direction_output(IO_PORTB_04, 0);
        gpio_direction_output(IO_PORTC_04, 0);
        gpio_direction_output(IO_PORTC_05, 0);
        gpio_direction_output(IO_PORTA_00, 0);

        // Set segment pattern (0 = ON for Anode)
        unsigned char pattern = segment_table[digits[i]];
        for (int s = 0; s < 7; s++) {
            gpio_direction_output(seg_pins[s], !((pattern >> s) & 0x01));
        }

        // Enable current digit (HIGH = ON for Anode)
        gpio_direction_output(dig_pins[i], 1);

        delay_us_by_nop(2000); // 2ms per digit
    }
}

// Global buffer for the 4 digits
static u8 display_buffer[4] = {5, 6, 7, 8};

//void led_display_task(void *p) {
void led_display_task() {
    led_gpio_init();

    while (1) {
        // This function takes ~10ms to complete (2.5ms * 4 digits)
        display_refresh(display_buffer);
        wdt_clear();
        os_time_dly(1);
        // Feed the watchdog or allow other tasks to run
    }
}

void app_main()
{

    // Create the task in your App Start/Create section
    //os_task_create(led_display_task, NULL, 2, 512, 0, "led_task");
    os_task_create(led_display_task, NULL, 2, 256, 0, "led_task");

    struct intent it;

    if (!UPDATE_SUPPORT_DEV_IS_NULL()) {
        int update = 0;
        update = update_result_deal();
    }

    //printf(">>>>>>>>>>>>>>>>>app_main...\n");
    //printf(">>> v220,2022-11-23 >>>\n");

    if (get_charge_online_flag()) {
#if(TCFG_SYS_LVD_EN == 1)
        vbat_check_init();
#endif
    } else {
        check_power_on_voltage();
    }

#if TCFG_POWER_ON_NEED_KEY
    check_power_on_key();
#endif

#if TCFG_AUDIO_ENABLE
    extern int audio_dec_init();
    extern int audio_enc_init();
    audio_dec_init();
    audio_enc_init();
#endif/*TCFG_AUDIO_ENABLE*/

#if TCFG_KWS_VOICE_RECOGNITION_ENABLE
    jl_kws_main_user_demo();
#endif /* #if TCFG_KWS_VOICE_RECOGNITION_ENABLE */

    init_intent(&it);

#if CONFIG_APP_SPP_LE
    it.name = "spp_le";
    it.action = ACTION_SPPLE_MAIN;

#elif CONFIG_APP_AT_COM || CONFIG_APP_AT_CHAR_COM
    it.name = "at_com";
    it.action = ACTION_AT_COM;

#elif CONFIG_APP_DONGLE
    it.name = "dongle";
    it.action = ACTION_DONGLE_MAIN;

#elif CONFIG_APP_MULTI
    it.name = "multi_conn";
    it.action = ACTION_MULTI_MAIN;

#elif CONFIG_APP_NONCONN_24G
    it.name = "nonconn_24g";
    it.action = ACTION_NOCONN_24G_MAIN;

#elif CONFIG_APP_HILINK
    it.name = "hilink";
    it.action = ACTION_HILINK_MAIN;

#elif CONFIG_APP_LL_SYNC
    it.name = "ll_sync";
    it.action = ACTION_LL_SYNC;

#elif CONFIG_APP_TUYA
    it.name = "tuya";
    it.action = ACTION_TUYA;

#elif CONFIG_APP_CENTRAL
    it.name = "central";
    it.action = ACTION_CENTRAL_MAIN;

#elif CONFIG_APP_DONGLE
    it.name = "dongle";
    it.action = ACTION_DONGLE_MAIN;

#elif CONFIG_APP_BEACON
    it.name = "beacon";
    it.action = ACTION_BEACON_MAIN;

#elif CONFIG_APP_IDLE
    it.name = "idle";
    it.action = ACTION_IDLE_MAIN;

#elif CONFIG_APP_CONN_24G
    it.name = "conn_24g";
    it.action = ACTION_CONN_24G_MAIN;

#elif CONFIG_APP_FINDMY
    it.name = "findmy";
    it.action = ACTION_FINDMY;

#elif CONFIG_APP_FTMS
    it.name = "ftms";
    it.action = ACTION_FTMS;

#else
    while (1) {
        printf("no app!!!");
    }
#endif


    log_info("run app>>> %s", it.name);
    log_info("%s,%s", __DATE__, __TIME__);

    start_app(&it);

#if TCFG_CHARGE_ENABLE
    set_charge_event_flag(1);
#endif
}

/*
 * app模式切换
 */
void app_switch(const char *name, int action)
{
    struct intent it;
    struct application *app;

    log_info("app_exit\n");

    init_intent(&it);
    app = get_current_app();
    if (app) {
        /*
         * 退出当前app, 会执行state_machine()函数中APP_STA_STOP 和 APP_STA_DESTORY
         */
        it.name = app->name;
        it.action = ACTION_BACK;
        start_app(&it);
    }

    /*
     * 切换到app (name)并执行action分支
     */
    it.name = name;
    it.action = action;
    start_app(&it);
}

int eSystemConfirmStopStatus(void)
{
    /* 系统进入在未来时间里，无任务超时唤醒，可根据用户选择系统停止，或者系统定时唤醒(100ms) */
    //1:Endless Sleep
    //0:100 ms wakeup
    /* log_info("100ms wakeup"); */
    return 1;
}

__attribute__((used)) int *__errno()
{
    static int err;
    return &err;
}


