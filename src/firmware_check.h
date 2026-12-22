/* Words of RTOS code that must match before anything is written to the camera.
 * They identify Insta360 ONE RS firmware v2.0.11.4_build3 and cover the code that
 * uses each address this port relies on. Any mismatch: the program stops. */
static const struct { uint32_t addr, word; } FIRMWARE[] = {
    { 0x05C3438u, 0xE12FFF33u }, /* message dispatch */
    { 0x01852A8u, 0xE30F34A8u }, /* LCD struct low */
    { 0x01852ACu, 0xE340316Eu }, /* LCD struct high */
    { 0x0565D94u, 0xE1A0C00Du }, /* button handler entry */
    { 0x0565DA4u, 0xE3084858u }, /* button handler state low */
    { 0x0565DA8u, 0xE34042F0u }, /* button handler state high */
    { 0x0565DB4u, 0xE5D431C8u }, /* button block test */
    { 0x056669Cu, 0xE1A0C00Du }, /* touch handler A entry */
    { 0x0566B3Cu, 0xE1A0C00Du }, /* touch handler B entry */
    { 0x0676700u, 0xE3023700u }, /* GUI ready byte low */
    { 0x0676704u, 0xE340338Au }, /* GUI ready byte high */
    { 0x05A8D98u, 0xE30D7A60u }, /* gyro state low */
    { 0x05A8DB4u, 0xE3407198u }, /* gyro state high */
    { 0x05A62D8u, 0xE30D9724u }, /* button state low */
    { 0x05A62E4u, 0xE3409198u }, /* button state high */
    { 0x0AC8704u, 0xE30B7434u }, /* touch x low */
    { 0x0AC870Cu, 0xE34073B5u }, /* touch x high */
    { 0x05B4388u, 0xE30D285Cu }, /* touch task stack low */
};
