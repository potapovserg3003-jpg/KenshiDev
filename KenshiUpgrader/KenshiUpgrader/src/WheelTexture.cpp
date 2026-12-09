#include "WheelTexture.h"
#include <ogre/OgreTextureManager.h>
#include <ogre/OgreHardwarePixelBuffer.h>
#include <ogre/OgrePixelFormat.h>
#include <cmath>
#include <cstring>

#ifdef _MSC_VER
#define snprintf _snprintf
#endif

bool WheelTexture::Init()
{
    m_name = "KenshiUpgraderWheel";
    try
    {
        Ogre::TextureManager::getSingleton().createManual(
            m_name, Ogre::ResourceGroupManager::DEFAULT_RESOURCE_GROUP_NAME,
            Ogre::TEX_TYPE_2D, 256, 256, 0,
            Ogre::PF_A8R8G8B8, Ogre::TU_DYNAMIC_WRITE_ONLY_DISCARDABLE);
    }
    catch (...) { return false; }
    return true;
}

void WheelTexture::Redraw(float chance, float needleDeg)
{
    const int C = 128, R = 120;
    const float sweep = 360.0f * (chance < 0.0f ? 0.0f : (chance > 0.75f ? 0.75f : chance));

    for (int y = 0; y < 256; ++y)
    for (int x = 0; x < 256; ++x)
    {
        float dx = (float)(x - C), dy = (float)(y - C);
        float r = sqrtf(dx * dx + dy * dy);
        unsigned int px = 0x00000000; 

        if (r <= (float)R && r >= (float)(R - 5))
        {
            px = 0xFF000000; // Чёрное кольцо
        }
        else if (r < (float)(R - 5))
        {
            float ang = atan2f(dx, -dy) * 180.0f / 3.14159265f;
            if (ang < 0) ang += 360.0f;
            px = (ang <= sweep) ? 0xFF00A000 : 0xFFFFFFFF; // Зелёная зона / белый фон
        }

        // Оранжевая стрелка
        if (r > 8.0f && r < (float)(R - 8))
        {
            float ang = atan2f(dx, -dy) * 180.0f / 3.14159265f;
            if (ang < 0) ang += 360.0f;
            float d = fabsf(ang - needleDeg);
            if (d > 180.0f) d = 360.0f - d;
            if (d < 2.5f) px = 0xFF0080FF; 
        }

        m_pixels[y * 256 + x] = px;
    }

    Ogre::TexturePtr tex = Ogre::TextureManager::getSingleton().getByName(m_name);
    if (tex.isNull()) return;
    
    Ogre::HardwarePixelBufferSharedPtr buf = tex->getBuffer();
    buf->lock(Ogre::HardwareBuffer::HBL_DISCARD);
    const Ogre::PixelBox& dst = buf->getCurrentLock();
    
    // Безопасное копирование с учётом выравнивания строк (pitch)
    unsigned char* dstData = static_cast<unsigned char*>(dst.data);
    size_t dstPitch = dst.rowPitch * 4; // 4 байта на пиксель (A8R8G8B8)
    
    for (int y = 0; y < 256; ++y) {
        std::memcpy(dstData + y * dstPitch, &m_pixels[y * 256], 256 * 4);
    }
    
    buf->unlock();
}