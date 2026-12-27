/**
 * @file    app_tasks.h
 * @brief   Glue between CubeMX code and the application:
 *          - App_PreRtosInit()        main.c, USER CODE 2 (before the scheduler)
 *          - App_CreateRtosObjects()  freertos.c, USER CODE RTOS_QUEUES
 *          - task entry points named in the .ioc (FreeRTOS > Tasks, "As external")
 */
#ifndef APP_TASKS_H
#define APP_TASKS_H

#include "cmsis_os.h"
#include "app_types.h"

/* Queues shared by the modules */
extern osMessageQueueId_t g_inputQueue;     /* InputEvent:    input/UART -> game */
extern osMessageQueueId_t g_feedbackQueue;  /* uint8_t FeedbackEvent: game -> fb  */
extern osMessageQueueId_t g_storageQueue;   /* StorageMsg:    game -> storage    */
extern osMutexId_t        g_crcMutex;       /* hardware CRC unit                 */

/* Task handles created by CubeMX in freertos.c */
extern osThreadId_t gameTaskHandle;
extern osThreadId_t inputTaskHandle;
extern osThreadId_t feedbackTaskHandle;
extern osThreadId_t storageTaskHandle;

void App_PreRtosInit(void);
void App_CreateRtosObjects(void);
void App_IdleHook(void);
void App_Fatal(const char *why);

void GameTask_Entry(void *argument);
void InputTask_Entry(void *argument);
void FeedbackTask_Entry(void *argument);
void StorageTask_Entry(void *argument);

#endif /* APP_TASKS_H */
