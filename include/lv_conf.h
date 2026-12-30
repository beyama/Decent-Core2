#ifndef LV_CONF_H
#define LV_CONF_H
#ifdef ARDUINO
#define LV_COLOR_DEPTH 16
#define LV_MEM_SIZE (128 * 1024U)
#ifndef __ASSEMBLER__
#ifdef __cplusplus
extern "C"
#endif
void *core2_lv_pool(unsigned bytes);
#define LV_MEM_POOL_ALLOC core2_lv_pool
#endif
#define LV_DEF_REFR_PERIOD 24
#else
#define LV_COLOR_DEPTH 32
#define LV_MEM_SIZE (256 * 1024U)
#endif
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_32 1
#define LV_FONT_MONTSERRAT_40 1
#define LV_USE_THORVG_INTERNAL 0
#define LV_BUILD_EXAMPLES 0
#define LV_BUILD_DEMOS 0
#endif
