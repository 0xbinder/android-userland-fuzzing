#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "../jenv/include/jenv.h"

#define BUFFER_SIZE 256

/* Target JNI function */
extern jstring Java_com_binderlabs_MainActivity_processInput(
    JNIEnv* env,
    jobject,
    jstring input);

static JavaCTX ctx;

/* Fuzz loop */
void fuzz_one_input(const uint8_t *buffer, size_t length) {
    char tmp[BUFFER_SIZE + 1];
    if (length > BUFFER_SIZE) length = BUFFER_SIZE;
    memcpy(tmp, buffer, length);
    tmp[length] = '\0';

    jstring jInput = (*ctx.env)->NewStringUTF(ctx.env, tmp);

    Java_com_binderlabs_MainActivity_processInput(ctx.env, NULL, jInput);

    (*ctx.env)->DeleteLocalRef(ctx.env, jInput);
}

int main(void) {
    int status;
    uint8_t buffer[BUFFER_SIZE];

    ssize_t rlength = fread(buffer, 1, BUFFER_SIZE, stdin);
    if (rlength < 0) return errno;

    if ((status = init_java_env(&ctx, NULL, 0)) != 0) {
        return status;
    }

    fuzz_one_input(buffer, (size_t)rlength);
    return 0;
}