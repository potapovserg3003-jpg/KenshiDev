#pragma once
#include <cstring>

class WheelTexture
{
public:
    WheelTexture();
    bool Init();
    // rotation — угол поворота сектора (градусы), указатель всегда сверху
    void Redraw(float chance, float rotation);

private:
    char m_name[64];
    unsigned char m_pixels[256 * 256 * 4];
};