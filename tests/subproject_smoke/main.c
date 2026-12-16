#include <cnn/cnn.h>

int main(void) {
    cnn_model model;
    double image[CNN_PIXELS] = {0};
    double p[CNN_CLASSES];
    return cnn_init(&model, 1) && cnn_predict(&model, image, p) && p[0] == 0.5 ? 0 : 1;
}
