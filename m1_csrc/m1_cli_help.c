/* See COPYING.txt for license details. */

#include "main.h"
#include "m1_cli.h"
#include "FreeRTOS.h"

#define M1_LOGDB_TAG	"CLI"

static const char *const help_groups[] = {
    "0 keyboard;1 buzzer;2 font;3 text;4 clear\r\n",
    "10 create;11 close;12 open;13 write;14 read;17 delete;18 format;19 list\r\n",
    "20 blink;21 off;22 red;23 green;24 blue\r\n",
    "30 light;31 sleep;32 clear;33 contrast;34 ratio;35 retry\r\n",
    "40 IR TX\r\n",
    "50 off;51 reboot;52 charger;53 gauge;54 USB-PD;59 battery\r\n",
    "60 init;61 CW TX;62 power;63 RX;64 front;65 FLEX4;68 RSSI;69 state\r\n",
    "70 init;71 APs;72 AT;73 LZ4;74 sizes;78 reset;79 deinit\r\n",
    "80 external 3V3;81 external 5V\r\n",
    "90 NFC test\r\n",
};

BaseType_t cmd_m1_mtest_help(void)
{
	M1_LOG_N(M1_LOGDB_TAG,
	    "mtest <cmd> [params]\r\n"
	    "0-9 sys;10-19 SD;20-29 LED;30-39 LCD;40-49 IR\r\n"
	    "50-59 pwr;60-69 RF;70-79 ESP;80-89 IO;90-99 NFC\r\n\r\n");
	vTaskDelay(1);
	return pdFALSE;
}

void cmd_m1_mtest_help_group(uint8_t group)
{
	if (group < sizeof(help_groups) / sizeof(help_groups[0])) {
		M1_LOG_N(M1_LOGDB_TAG, help_groups[group]);
		vTaskDelay(1);
	}
}
