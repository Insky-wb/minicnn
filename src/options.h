#ifndef CNN_OPTIONS_H
#define CNN_OPTIONS_H

#include <stdint.h>

typedef enum { DEMO, TRAIN, EVALUATE, PREDICT } command;

// 路径借用命令行参数或字符串常量，调用方无需释放。dir 为 NULL 时使用合成数据。
typedef struct {
    command mode;
    const char *dir;
    const char *model;
    const char *output;
    const char *input;

    int verbose;
    int invert; // -1 自动判断背景极性，0 不反色，1 强制反色
    int samples;
    int epochs;
    int batch;
    double rate;
    uint32_t seed;
} options;

int parse_options(options *opt, int argc, char **argv);
void usage(void);

#endif
