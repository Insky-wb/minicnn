#include "options.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void usage(void) {
    puts("cnn                         Run the synthetic demo\n"
         "cnn train [-d synthetic|MNIST_DIR] [-e N] [-l RATE] [-b N] [-n N] [-s SEED] [-o FILE]\n"
         "cnn evaluate -m FILE [-d synthetic|MNIST_DIR] [-n N]\n"
         "cnn predict -m FILE -i IMAGE [--invert]\n"
         "  -d --dataset     synthetic (default) or directory with MNIST IDX files\n"
         "  -e --epochs      training epochs (default 10)\n"
         "  -l --learning-rate   SGD rate in (0,1] (default 0.03)\n"
         "  -b --batch-size  samples per update (1..4096, default 1)\n"
         "  -n --samples     samples per epoch or evaluation (160 synthetic, all MNIST)\n"
         "  -s --seed        initialization seed (default 42)\n"
         "  -o --output      save model (default model.bin)\n"
         "  -m --model       saved model path\n"
         "  -i --input       PNG, JPEG, BMP or PGM image\n"
         "     --invert      force invert brightness (auto-detected by default)\n"
         "  -v --verbose     show details\n"
         "  -h --help        show usage\n"
         "     --version     show version");
}

static int parse_unsigned(const char *value, uint32_t max, uint32_t *out) {
    if (!*value || strspn(value, "0123456789") != strlen(value))
        return 0;
    char *end = NULL;
    errno = 0;
    unsigned long x = strtoul(value, &end, 10);
    if (errno || *end || x > max)
        return 0;
    *out = (uint32_t)x;
    return 1;
}

static int matches(const char *key, const char *short_opt, const char *long_opt) {
    return strcmp(key, short_opt) == 0 || strcmp(key, long_opt) == 0;
}

static int parse_count(const char *value, uint32_t limit, int *out) {
    uint32_t count;
    if (!parse_unsigned(value, limit, &count) || count == 0)
        return 0;
    *out = (int)count;
    return 1;
}

static int parse_rate(const char *value, double *out) {
    char *end = NULL;
    errno = 0;
    double rate = strtod(value, &end);
    if (errno || *end || !(rate > 0 && rate <= 1))
        return 0;
    *out = rate;
    return 1;
}

static int parse_value(options *opt, const char *key, const char *value) {
    if (opt->mode != TRAIN && matches(key, "-m", "--model")) {
        opt->model = value;
        return 1;
    }
    if (opt->mode == PREDICT) {
        if (!matches(key, "-i", "--input"))
            return 0;
        opt->input = value;
        return 1;
    }

    if (matches(key, "-d", "--dataset")) {
        opt->dir = strcmp(value, "synthetic") == 0 ? NULL : value;
        return 1;
    }
    if (matches(key, "-n", "--samples"))
        return parse_count(value, 10000000, &opt->samples);

    if (opt->mode != TRAIN)
        return 0;
    if (matches(key, "-o", "--output")) {
        opt->output = value;
        return 1;
    }
    if (matches(key, "-s", "--seed"))
        return parse_unsigned(value, UINT32_MAX, &opt->seed);
    if (matches(key, "-e", "--epochs"))
        return parse_count(value, 1000000, &opt->epochs);
    if (matches(key, "-b", "--batch-size"))
        return parse_count(value, 4096, &opt->batch);
    if (matches(key, "-l", "--learning-rate"))
        return parse_rate(value, &opt->rate);
    return 0;
}

int parse_options(options *opt, int argc, char **argv) {
    *opt = (options){
        .mode = DEMO,
        .output = "model.bin",
        .epochs = 10,
        .rate = 0.03,
        .batch = 1,
        .seed = 42,
        .invert = -1,
    };
    if (argc == 1)
        return 1;

    if (strcmp(argv[1], "train") == 0)
        opt->mode = TRAIN;
    else if (strcmp(argv[1], "evaluate") == 0)
        opt->mode = EVALUATE;
    else if (strcmp(argv[1], "predict") == 0)
        opt->mode = PREDICT;
    else
        return 0;

    for (int i = 2; i < argc; ++i) {
        const char *key = argv[i];
        if (matches(key, "-v", "--verbose")) {
            opt->verbose = 1;
            continue;
        }
        if (opt->mode == PREDICT && strcmp(key, "--invert") == 0) {
            opt->invert = 1;
            continue;
        }

        ++i;
        if (i == argc || !*argv[i] || argv[i][0] == '-')
            return 0;
        if (!parse_value(opt, key, argv[i]))
            return 0;
    }

    if (opt->mode == PREDICT)
        return opt->model && opt->input;
    return opt->mode == TRAIN || opt->model;
}
