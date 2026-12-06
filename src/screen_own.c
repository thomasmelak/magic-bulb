/** \file
 * Magic Bulb owns the screen. See screen_own.h.
 */
#include "dryos.h"
#include "bmp.h"
#include "menu.h"
#include "config.h"
#include "mem.h"
#include "patch.h"
#include "screen_own.h"

/* Display controller registers that hold the address of the bitmap
 * overlay being shown (Canon writes both; see qemu-eos hw/eos/eos.c). */
#define DISP_BMP_ADDR_A  0xC0F140D0
#define DISP_BMP_ADDR_B  0xC0F140D4

#if defined(CONFIG_1100D)
/* SetBitmapVramAddress(addr): Canon's only caller that points the display
 * at a bitmap buffer ("SetBitmapVramAddress pBitmap_Address=%x").
 * From the 1100D 1.0.5 stub list, still to be confirmed on a ROM dump. */
#define SET_BMP_VRAM_ADDR 0xFF062AF4
#endif

/* Off by default until it has run in QEMU on a ROM dump of the camera. */
static CONFIG_INT("screen.own", screen_own_enabled, 0);

static uint8_t *own_alloc = 0;      /* what fio_malloc gave us */
static uint8_t *own_start = 0;      /* start of our 960x540 buffer */
static volatile int owned = 0;
static int hook_ok = 0;

static volatile uint32_t canon_req = 0;   /* last address Canon asked the display to show */
static volatile int canon_req_seen = 0;
static uint32_t canon_reg_guess = 0;      /* what to give back if Canon never asked */
static uint32_t own_reg = 0;              /* what we show while we own the screen */

#define PHYS(a) ((uint32_t)(a) & ~0x40000000u)

/* map an address inside one of Canon's two bitmap buffers to the same
 * place in ours, keeping Canon's cache bit; 0 when it isn't one of them */
static uint32_t to_own(uint32_t a)
{
    if (!own_start)
        return 0;

    uint32_t pa = PHYS(a);
    uint32_t bits = a & 0x40000000u;
    uint32_t bases[2] = {
        PHYS(BMP_VRAM_START(bmp_vram_canon())),
        PHYS(BMP_VRAM_START(bmp_vram_idle())),
    };

    for (int i = 0; i < 2; i++)
    {
        if (pa >= bases[i] && pa < bases[i] + BMP_VRAM_SIZE)
            return (PHYS(own_start) + (pa - bases[i])) | bits;
    }
    return 0;
}

static void show(uint32_t reg)
{
    EngDrvOut(DISP_BMP_ADDR_A, reg);
    EngDrvOut(DISP_BMP_ADDR_B, reg);
}

#ifdef SET_BMP_VRAM_ADDR
/* runs at the start of SetBitmapVramAddress; regs[0] is its argument */
static void set_bmp_vram_hook(uint32_t *regs, uint32_t *stack, uint32_t pc)
{
    canon_req = regs[0];
    canon_req_seen = 1;

    if (owned)
    {
        uint32_t mine = to_own(regs[0]);
        if (mine)
        {
            own_reg = mine;
            regs[0] = mine;     /* Canon keeps flipping its buffers; the display stays on ours */
        }
    }
}
#endif

int screen_own_active(void)
{
    return owned;
}

uint8_t *screen_own_vram(void)
{
    return owned ? own_start : 0;
}

void screen_own_take(void)
{
    if (owned || !hook_ok || !own_start)
        return;

    BMP_LOCK(
        uint8_t *canon = BMP_VRAM_START(bmp_vram_canon());
        uint32_t canon_reg = canon_req_seen ? canon_req : PHYS(bmp_vram_canon());
        uint32_t mine = to_own(canon_reg);

        if (mine)
        {
            /* same pixels in both buffers, so the switch itself can't flash */
            memcpy(own_start, canon, BMP_VRAM_SIZE);
            canon_reg_guess = canon_reg;
            own_reg = mine;
            owned = 1;
            show(own_reg);
        }
    )
}

void screen_own_release(void)
{
    if (!owned)
        return;

    BMP_LOCK(
        owned = 0;
        show(canon_req_seen ? canon_req : canon_reg_guess);
    )
}

void screen_own_tick(void)
{
    /* Canon also re-initialises the display (display on, mode changes)
     * without going through the hooked call; put ours back */
    if (owned)
        show(own_reg);
}

static struct menu_entry screen_own_menu[] =
{
    {
        .name   = "Own the screen",
        .priv   = &screen_own_enabled,
        .max    = 1,
        .help   = "Show only Magic Bulb's screen buffer; Canon draws off screen.",
        .help2  = "Takes effect after restarting the camera.",
    },
};

static void screen_own_init()
{
    menu_add("Debug", screen_own_menu, COUNT(screen_own_menu));

#ifdef SET_BMP_VRAM_ADDR
    if (!screen_own_enabled)
        return;

    /* must start with STMFD SP!, {..., LR}, or this isn't the function we expect */
    uint32_t first = MEM(SET_BMP_VRAM_ADDR);
    if ((first & 0xFFFF4000) != 0xE92D4000)
        return;

    /* 4K-aligned plus 8, the layout Canon's own buffers have, so BMP_VRAM_START works on it */
    own_alloc = fio_malloc(BMP_VRAM_SIZE + 0x1000 + 8);
    if (!own_alloc)
        return;
    own_start = (uint8_t *)((((uintptr_t)own_alloc + 0xFFF) & ~0xFFF) + 8);
    memset(own_start, 0, BMP_VRAM_SIZE);

    if (patch_hook_function(SET_BMP_VRAM_ADDR, first, set_bmp_vram_hook,
                            "Magic Bulb: own the screen") == 0)
    {
        hook_ok = 1;
    }
    else
    {
        fio_free(own_alloc);
        own_alloc = own_start = 0;
    }
#endif
}

INIT_FUNC(__FILE__, screen_own_init);
