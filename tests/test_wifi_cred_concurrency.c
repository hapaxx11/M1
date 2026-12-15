#define _POSIX_C_SOURCE 200809L
#include "unity.h"

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FREERTOS_H_STUB
#define TASK_H_STUB
#define SEMPHR_H_STUB
typedef pthread_mutex_t *SemaphoreHandle_t;
typedef int BaseType_t;
#define pdTRUE 1
#define portMAX_DELAY 0xffffffffu

static pthread_mutex_t critical = PTHREAD_MUTEX_INITIALIZER;
#define taskENTER_CRITICAL() pthread_mutex_lock(&critical)
#define taskEXIT_CRITICAL() pthread_mutex_unlock(&critical)

static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t state_changed = PTHREAD_COND_INITIALIZER;
static pthread_t first_thread;
static pthread_t second_thread;
static bool first_paused, release_first, second_attempted, second_entered, second_done;

enum operation { LOAD, SAVE, DELETE, FIND };

static SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    SemaphoreHandle_t mutex = malloc(sizeof(*mutex));
    if (mutex && pthread_mutex_init(mutex, NULL) != 0) {
        free(mutex);
        return NULL;
    }
    return mutex;
}

static void vSemaphoreDelete(SemaphoreHandle_t mutex)
{
    pthread_mutex_destroy(mutex);
    free(mutex);
}

static BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, unsigned int timeout)
{
    (void)timeout;
    pthread_mutex_lock(&state_lock);
    if (first_paused && pthread_equal(pthread_self(), second_thread)) {
        second_attempted = true;
        pthread_cond_broadcast(&state_changed);
    }
    pthread_mutex_unlock(&state_lock);
    return pthread_mutex_lock(mutex) == 0 ? pdTRUE : 0;
}

static BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex)
{
    return pthread_mutex_unlock(mutex) == 0 ? pdTRUE : 0;
}

#include "../m1_csrc/m1_wifi_cred.c"

uint32_t m1_crypto_encrypt(uint8_t *buf, uint32_t len, uint32_t size)
{
    (void)buf;
    return len <= size ? len : 0;
}

uint32_t m1_crypto_decrypt(uint8_t *buf, uint32_t len)
{
    (void)buf;
    pthread_mutex_lock(&state_lock);
    if (pthread_equal(pthread_self(), first_thread)) {
        first_paused = true;
        pthread_cond_broadcast(&state_changed);
        while (!release_first)
            pthread_cond_wait(&state_changed, &state_lock);
    } else if (first_paused && pthread_equal(pthread_self(), second_thread)) {
        second_entered = true;
        pthread_cond_broadcast(&state_changed);
    }
    pthread_mutex_unlock(&state_lock);
    return len;
}

void setUp(void) {}
void tearDown(void) {}

static void *load_first(void *arg)
{
    wifi_credential_t creds[WIFI_CRED_MAX_STORED];
    (void)arg;
    return (void *)(uintptr_t)wifi_cred_load_all(creds, WIFI_CRED_MAX_STORED);
}

static void *load_second(void *arg)
{
    wifi_credential_t creds[WIFI_CRED_MAX_STORED];
    enum operation op = *(enum operation *)arg;
    uintptr_t result = 0;
    switch (op) {
    case LOAD: result = wifi_cred_load_all(creds, WIFI_CRED_MAX_STORED); break;
    case SAVE: result = wifi_cred_save("other", "example"); break;
    case DELETE: result = wifi_cred_delete("synthetic"); break;
    case FIND: result = wifi_cred_find("synthetic", &creds[0]); break;
    }
    pthread_mutex_lock(&state_lock);
    second_done = true;
    pthread_cond_broadcast(&state_changed);
    pthread_mutex_unlock(&state_lock);
    return (void *)result;
}

static void test_concurrent_operations_are_serialized(void)
{
    char tmp[] = "/tmp/m1-wifi-cred-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(tmp));
    TEST_ASSERT_EQUAL_INT(0, chdir(tmp));
    TEST_ASSERT_EQUAL_INT(0, mkdir("0:", 0700));
    TEST_ASSERT_EQUAL_INT(0, mkdir("0:/System", 0700));
    enum operation operations[] = { LOAD, FIND, SAVE, DELETE };
    for (size_t i = 0; i < sizeof(operations) / sizeof(operations[0]); i++) {
        TEST_ASSERT_TRUE(wifi_cred_save("synthetic", "example"));
        first_paused = release_first = second_attempted = second_entered = second_done = false;
        TEST_ASSERT_EQUAL_INT(0, pthread_create(&first_thread, NULL, load_first, NULL));
        pthread_mutex_lock(&state_lock);
        while (!first_paused)
            pthread_cond_wait(&state_changed, &state_lock);
        TEST_ASSERT_EQUAL_INT(0, pthread_create(&second_thread, NULL, load_second, &operations[i]));
        while (!second_attempted && !second_entered && !second_done)
            pthread_cond_wait(&state_changed, &state_lock);
        bool serialized = second_attempted && !second_entered && !second_done;
        release_first = true;
        pthread_cond_broadcast(&state_changed);
        pthread_mutex_unlock(&state_lock);

        void *first_result;
        void *second_result;
        TEST_ASSERT_EQUAL_INT(0, pthread_join(first_thread, &first_result));
        TEST_ASSERT_EQUAL_INT(0, pthread_join(second_thread, &second_result));
        TEST_ASSERT_TRUE_MESSAGE(serialized, "credential operations must not overlap");
        TEST_ASSERT_GREATER_THAN_UINT8(0, (uintptr_t)first_result);
        TEST_ASSERT_GREATER_THAN_UINT8(0, (uintptr_t)second_result);
    }
    TEST_ASSERT_FALSE(wifi_cred_delete("synthetic"));
    TEST_ASSERT_FALSE(wifi_cred_save("", "example"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_concurrent_operations_are_serialized);
    return UNITY_END();
}
