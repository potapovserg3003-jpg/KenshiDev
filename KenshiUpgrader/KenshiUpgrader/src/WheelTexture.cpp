#include "WheelTexture.h"
#include <ogre/OgreTextureManager.h>
#include <ogre/OgreImage.h>
#include <ogre/OgreHardwarePixelBuffer.h>
#include <ogre/OgrePixelFormat.h>
#include <ogre/OgreResourceGroupManager.h>
#include <Debug.h>
#include <cmath>
#include <cstring>

WheelTexture::WheelTexture()
{
    strcpy_s(m_name, sizeof(m_name), "KenshiUpgraderWheel");
    memset(m_pixels, 0, sizeof(m_pixels));
}

bool WheelTexture::Init()
{
    try
    {
        Ogre::TexturePtr existing = Ogre::TextureManager::getSingleton().getByName(m_name);
        if (!existing.isNull()) { DebugLog("KenshiUpgrader: wheel texture exists"); return true; }

        Redraw(0.0f, 0.0f);  // сначала рисуем в буфер

        Ogre::Image img;
        img.loadDynamicImage(m_pixels, 256, 256, 1, Ogre::PF_R8G8B8A8, false, 1, 0);

        Ogre::TexturePtr tex = Ogre::TextureManager::getSingleton().loadImage(
            m_name, Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME, img);

        if (tex.isNull()) { DebugLog("KenshiUpgrader: loadImage NULL"); return false; }
        DebugLog("KenshiUpgrader: wheel texture created");
        return true;
    }
    catch (Ogre::Exception& e)
    {
        DebugLog("KenshiUpgrader: Init exc: " + std::string(e.getFullDescription()));
        return false;
    }
    catch (...) { DebugLog("KenshiUpgrader: Init unknown exc"); return false; }
}

void WheelTexture::Redraw(float chance, float rotation)
{
    const int SIZE = 256;
    const int C = 128;
    const int OUTER_R = 118;
    const int INNER_R = 96;
    const int HUB_R = 20;

    float c = chance < 0 ? 0 : (chance > 0.75f ? 0.75f : chance);
    const float sweep = 360.0f * c;

    // !!! НОРМАЛИЗАЦИЯ — это и есть исправление бага «всё оранжевое»
    float rot = fmodf(rotation, 360.0f);
    if (rot < 0) rot += 360.0f;

    for (int y = 0; y < SIZE; ++y)
    {
        for (int x = 0; x < SIZE; ++x)
        {
            float dx = (float)(x - C);
            float dy = (float)(y - C);
            float r = sqrtf(dx * dx + dy * dy);

            unsigned char R = 0, G = 0, B = 0, A = 0;

            if (r <= (float)OUTER_R)
            {
                // угол пикселя: 0° = вверх, по часовой
                float ang = atan2f(dx, -dy) * 180.0f / 3.14159265f;
                if (ang < 0) ang += 360.0f;

                if (r > (float)INNER_R)
                {
                    // внешнее тёмное кольцо
                    R = 35; G = 35; B = 35; A = 255;
                }
                else if (r < (float)HUB_R)
                {
                    // центральный хаб
                    R = 25; G = 25; B = 25; A = 255;
                    if (r > (float)HUB_R - 2) { R = 220; G = 220; B = 220; A = 255; }
                }
                else
                {
                    // сектор: зелёный если (ang - rot) в [0, sweep]
                    float rel = ang - rot;
                    if (rel < 0) rel += 360.0f;
                    if (rel <= sweep)
                    {
                        R = 40; G = 190; B = 60; A = 255;   // зона успеха
                    }
                    else
                    {
                        R = 210; G = 205; B = 190; A = 255; // промах
                    }

                    // деления-спицы каждые 30°
                    float mod = fmodf(rel, 30.0f);
                    if (mod < 1.2f || mod > 28.8f) { R = 25; G = 25; B = 25; A = 255; }

                    // граница зелёного сектора
                    if (fabsf(rel - sweep) < 1.5f) { R = 0; G = 0; B = 0; A = 255; }
                }
            }

            int idx = (y * SIZE + x) * 4;
            m_pixels[idx + 0] = R;
            m_pixels[idx + 1] = G;
            m_pixels[idx + 2] = B;
            m_pixels[idx + 3] = A;
        }
    }

    // указатель-треугольник СВЕРХУ (неподвижный), рисуем поверх
    for (int y = 0; y < SIZE; ++y)
    {
        for (int x = 0; x < SIZE; ++x)
        {
            // треугольник: вершина внизу (у края колеса), основание сверху
            int tipY = C - INNER_R + 6;     // кончик смотрит вниз
            int topY = C - OUTER_R - 14;    // основание сверху
            if (y >= topY && y <= tipY)
            {
                float t = (float)(tipY - y) / (float)(tipY - topY); // 0 у кончика, 1 у основания
                int halfW = (int)(t * 12.0f);
                if (abs(x - C) <= halfW)
                {
                    int idx = (y * SIZE + x) * 4;
                    m_pixels[idx + 0] = 255; m_pixels[idx + 1] = 120; m_pixels[idx + 2] = 0; m_pixels[idx + 3] = 255;
                }
            }
        }
    }

    try
    {
        Ogre::TexturePtr tex = Ogre::TextureManager::getSingleton().getByName(m_name);
        if (tex.isNull()) return;
        Ogre::HardwarePixelBufferSharedPtr buf = tex->getBuffer();
        buf->lock(Ogre::HardwareBuffer::HBL_DISCARD);
        const Ogre::PixelBox& pb = buf->getCurrentLock();
        unsigned char* dst = static_cast<unsigned char*>(pb.data);
        int rowBytes = (int)pb.rowPitch * 4;
        for (int y = 0; y < SIZE; ++y)
            memcpy(dst + y * rowBytes, &m_pixels[y * SIZE * 4], SIZE * 4);
        buf->unlock();
    }
    catch (Ogre::Exception& e)
    {
        DebugLog("KenshiUpgrader: Redraw exc: " + std::string(e.getFullDescription()));
    }
    catch (...) { DebugLog("KenshiUpgrader: Redraw unknown exc"); }
}