#pragma once
#include <cstdint>

/* Минимальный OSD поверх видео: FPS превью, матрицы и кодера. */
class Ui {
  public:
    static bool Init();

    /* Перерисовывает OSD и переключает слой по VBLANK. */
    static void Update(uint32_t displayFps, uint32_t sensorFps, uint32_t encodedFps);
};
