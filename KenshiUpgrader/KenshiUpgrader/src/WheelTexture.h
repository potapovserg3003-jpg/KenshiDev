#pragma once
#include <string>

// Динамическая Ogre-текстура 256x256 с рулеткой:
// чёрное кольцо, зелёная зона победы (доля круга = chance),
// оранжевая стрелка под углом needleDeg (0 = вверх, по часовой).
class WheelTexture
{
public:
    bool Init();
    void Redraw(float chance, float needleDeg);
    const std::string& GetName() const { return m_name; }

private:
    std::string m_name;
    unsigned int m_pixels[256 * 256];
};
