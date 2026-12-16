#include "digits.h"
#include "options.h"
#include "session.h"

#include <cnn/version.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *error_message(cnn_status_t status) {
    switch (status) {
    case CNN_INVALID_ARGUMENT:
        return "invalid argument or buffer size";
    case CNN_OUT_OF_MEMORY:
        return "out of memory";
    case CNN_IO_ERROR:
        return "file I/O error";
    case CNN_INVALID_FORMAT:
        return "invalid or incomplete file";
    case CNN_NUMERIC_ERROR:
        return "numeric error";
    default:
        return "unknown error";
    }
}

static int train(cnn_model *model, const options *opt, const dataset *data, int count) {
    if (opt->dir)
        cnn_init_mnist(model, opt->seed);
    else
        cnn_init(model, opt->seed);

    training_t training = {0};
    int batch = opt->batch < count ? opt->batch : count;
    cnn_status_t status = begin_training(&training, model, data, batch);

    if (opt->verbose)
        printf("Samples: %d, batch: %d, rate: %g, seed: %lu\n", count, opt->batch, opt->rate,
               (unsigned long)opt->seed);
    for (int epoch = 1; status == CNN_OK && epoch <= opt->epochs; ++epoch) {
        double loss;
        status = train_epoch(&training, count, opt->rate, &loss);
        if (status == CNN_OK)
            printf("Epoch %2d  mean loss %.6f\n", epoch, loss);
    }
    end_training(&training);

    if (status != CNN_OK) {
        fprintf(stderr, "Training failed: %s\n", error_message(status));
        return 0;
    }
    return 1;
}

static int save_model(const cnn_model *model, const options *opt) {
    cnn_status_t status = cnn_save_ex(model, opt->output);
    if (status != CNN_OK) {
        fprintf(stderr, "Cannot save model: %s (%s)\n", opt->output, error_message(status));
        return 0;
    }
    printf("Saved model: %s\n", opt->output);
    return 1;
}

static int evaluate(const cnn_model *model, const options *opt, const dataset *data, int count) {
    // 评估沿用训练时的线条位置，换一组可复现的噪声。
    uint32_t seed = 777;
    int hits = 0;
    for (int i = 0; i < count; ++i) {
        int label;
        prediction_t result;
        cnn_status_t status = evaluate_sample(model, data, i, &seed, &label, &result);
        if (status != CNN_OK) {
            fprintf(stderr, "Cannot evaluate sample %d: %s\n", i, error_message(status));
            return 0;
        }
        hits += result.best == label;
        if (opt->verbose)
            printf("%d: label=%d predicted=%d probability=%.6f\n", i, label, result.best,
                   result.probability[result.best]);
        if (opt->mode == DEMO && i < 2)
            printf("%s line: P(horizontal)=%.4f P(vertical)=%.4f\n",
                   label ? "Vertical" : "Horizontal", result.probability[0], result.probability[1]);
    }
    printf("Test accuracy: %d/%d (%.2f%%)\n", hits, count, 100.0 * hits / count);
    return 1;
}

static int predict(const cnn_model *model, const options *opt) {
    gray_image image = {0};
    cnn_status_t status = read_gray_image(opt->input, &image);
    if (status != CNN_OK) {
        fprintf(stderr, "Cannot predict image: %s (%s)\n", opt->input, error_message(status));
        return 0;
    }

    digit_set_t digits = {0};
    status = extract_digits(&image, opt->invert, model->side, &digits);
    release_gray_image(&image);
    if (status != CNN_OK) {
        fprintf(stderr, "Cannot predict image: %s (%s)\n", opt->input, error_message(status));
        return 0;
    }
    if (digits.count == 0) {
        fprintf(stderr, "No digits found in image: %s\n", opt->input);
        release_digits(&digits);
        return 0;
    }

    prediction_t *results = malloc((size_t)digits.count * sizeof *results);
    if (!results) {
        fputs("Cannot allocate prediction results\n", stderr);
        release_digits(&digits);
        return 0;
    }
    size_t stride = (size_t)model->side * (size_t)model->side;
    for (int i = 0; i < digits.count && status == CNN_OK; ++i)
        status = classify(model, digits.pixels + (size_t)i * stride, stride, &results[i]);
    if (status != CNN_OK) {
        fprintf(stderr, "Cannot predict image: %s (%s)\n", opt->input, error_message(status));
        free(results);
        release_digits(&digits);
        return 0;
    }

    int classes = cnn_classes(model);
    if (digits.count == 1) {
        const prediction_t *result = &results[0];
        printf("Prediction: %d", result->best);
        if (classes == CNN_CLASSES)
            printf(" (%s)", result->best ? "vertical" : "horizontal");
        printf("  probability=%.6f\n", result->probability[result->best]);
        if (opt->verbose) {
            for (int i = 0; i < classes; ++i)
                printf("P(%d)=%.8f\n", i, result->probability[i]);
        }
    } else {
        printf("Prediction: ");
        for (int i = 0; i < digits.count; ++i)
            printf("%d", results[i].best);
        printf("\n");
        for (int i = 0; i < digits.count; ++i) {
            printf("Digit %d: %d  probability=%.6f\n", i + 1, results[i].best,
                   results[i].probability[results[i].best]);
            if (opt->verbose) {
                for (int c = 0; c < classes; ++c)
                    printf("  P(%d)=%.8f\n", c, results[i].probability[c]);
            }
        }
    }
    free(results);
    release_digits(&digits);
    return 1;
}

static int run_dataset(cnn_model *model, const options *opt, const dataset *data) {
    int available = data->images ? data->count : 160;
    int count = opt->samples ? opt->samples : available;
    if (data->images && count > available) {
        fprintf(stderr, "Requested %d samples, only %d available\n", count, available);
        return 0;
    }

    switch (opt->mode) {
    case DEMO:
        return train(model, opt, data, count) && evaluate(model, opt, data, count);
    case TRAIN:
        return train(model, opt, data, count) && save_model(model, opt);
    case EVALUATE:
        return evaluate(model, opt, data, count);
    default:
        return 0;
    }
}

static int run(const options *opt, cnn_model *model) {
    if (opt->mode == PREDICT || opt->mode == EVALUATE) {
        cnn_status_t status = cnn_load_ex(model, opt->model);
        if (status != CNN_OK) {
            fprintf(stderr, "Cannot load model: %s (%s)\n", opt->model, error_message(status));
            return 0;
        }
        if (opt->mode == PREDICT)
            return predict(model, opt);
        if (model->side != (opt->dir ? CNN_MNIST_SIDE : CNN_SIDE)) {
            fputs("Dataset and model types differ. Check --dataset.\n", stderr);
            return 0;
        }
    }

    dataset data = {0};
    if (opt->dir) {
        cnn_status_t status = read_mnist(&data, opt->dir, opt->mode == TRAIN);
        if (status != CNN_OK) {
            fprintf(stderr, "Cannot read MNIST images and labels: %s (%s)\n", opt->dir,
                    error_message(status));
            return 0;
        }
    }

    int ok = run_dataset(model, opt, &data);
    release_dataset(&data);
    return ok;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        puts("Cnn v" CNN_VERSION_STRING);
        return 0;
    }
    if (argc >= 2 && (!strcmp(argv[argc - 1], "--help") || !strcmp(argv[argc - 1], "-h"))) {
        usage();
        return 0;
    }

    options opt;
    if (!parse_options(&opt, argc, argv)) {
        fputs("Invalid arguments. Try cnn --help.\n", stderr);
        return 2;
    }

    cnn_model *model = malloc(sizeof *model);
    if (!model) {
        fputs("Cannot allocate model\n", stderr);
        return 1;
    }
    int ok = run(&opt, model);
    free(model);
    return ok ? 0 : 1;
}
