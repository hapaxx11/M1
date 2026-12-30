/* See COPYING.txt for license details. */

/*
*
* m1_cli.h
*
* CLI commands for device testing
*
* M1 Project
*
*/
#ifndef M1_CLI_H_
#define M1_CLI_H_

#define M1_CLI_MAX_INPUT 6144

BaseType_t cmd_m1_mtest(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params);
BaseType_t cmd_ir(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params);
BaseType_t cmd_subghz(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params);
BaseType_t cmd_nfc(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params);
BaseType_t cmd_rfid(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params);

extern BaseType_t cmd_m1_mtest_help(void);
extern void cmd_m1_mtest_help_group(uint8_t group);

extern osThreadId_t cmdLineTaskHandle;
extern const osThreadAttr_t cmdLineTask_attributes;

#endif /* M1_CLI_H_ */
