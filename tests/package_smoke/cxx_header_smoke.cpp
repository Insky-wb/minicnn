#include <cnn/cnn.h>

int main(void) {
    cnn_model model;
    double image[CNN_PIXELS] = {0};
    double p[CNN_CLASSES];
    if (!cnn_init(&model, 1) || !cnn_predict(&model, image, p) || p[0] != 0.5)
        return 1;
    if (cnn_predict_ex(&model, image, CNN_PIXELS, p, CNN_CLASSES) != CNN_OK || p[0] != 0.5)
        return 1;
    cnn_workspace_t *work = cnn_workspace_create();
    if (!work)
        return 1;
    int label = 1;
    double loss;
    cnn_batch_t batch = {image, CNN_PIXELS, &label, 1};
    cnn_status_t status = cnn_train_batch_ex(&model, &batch, 0.1, &loss, work);
    cnn_workspace_destroy(work);
    return status == CNN_OK && loss > 0 ? 0 : 1;
}
