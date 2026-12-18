/*
 * MOON PATROL MC-1000 - conversao para o CCE MC-1000
 * ---------------------------------------------------
 * Parte do conjunto "MC 1000 - VZ200" do Marcelo, segunda
 * sequencia. Base declarada: o titulo "Moon Patrol" do
 * catalogo de software do Dick Smith Electronics VZ-200 e as
 * regras genericas do genero (veiculo lunar rolando sobre a
 * superficie, pulando crateras, atirando para a frente e para
 * cima, setores com bonus). Codigo, desenhos, cenario e sons
 * sao originais, escritos do zero em C (z88dk, alvo +mc1000);
 * nenhum codigo ou grafico de nenhum programa original foi
 * copiado ou consultado.
 *
 * Duas versoes de video, do mesmo fonte (build.sh):
 *  - CG6 (principal): 128x192, 4 cores, 6 KB de VRAM.
 *  - GR (-DGR_MODE): o modo GR do MC-1000, CG2 128x64,
 *    4 cores, 2 KB de VRAM -- a mesma resolucao grafica do
 *    VZ-200. Tela mais baixa: veiculo, pulo, crateras, rochas
 *    e HUD reescalados. Regras, controles e sons identicos.
 *
 * Motor reaproveitado dos portes anteriores do Marcelo
 * (Freeway v2 / HERO / River Raid / Lunar Lander, ja no
 * aparelho): modo de jogo do MC-1000 (fita principal com
 * -subtype=gaming, TLOAD, origem 0x0100, entrada 0x0200,
 * pagina 0x0100-0x01FF reinicializada, placar espelhado em
 * MC_SCOREA/MC_SCOREB, IRQ da ROM nao encadeada, IRQ propria
 * de 368 Hz so contando ticks), MC6847 com VRAM direta em
 * 0x8000 e CSS=0 (0=verde solo/mesas, 1=amarelo veiculo/HUD,
 * 2=azul ceu, 3=vermelho rochas/alertas), desenho incremental
 * (cenario desenhado uma vez; so os objetos moveis sao
 * apagados pelo fundo procedural e redesenhados quando mudam
 * de pixel; mesas, estrelas e pedrinhas rolam em parallax),
 * AY-3-8910 direto com reg7 reescrito a cada varredura da
 * matriz, e joystick 1 em paralelo a linha Y1 (sobe=I,
 * desce=Q, esquerda=Y, direita=1, fogo=9): quem comeca
 * escolhe o modo -- fogo = joystick (cima pula, fogo atira),
 * M/espaco = teclado (Q pula, M/espaco atira, O/P velocidade).
 * Sem isso Q (mesmo ponto do "baixo" do joystick) brigaria
 * com o pulo.
 *
 * Regras (um jogador):
 *  - O veiculo rola sozinho para a direita sobre a superficie
 *    lunar; esquerda freia, direita acelera (tres velocidades).
 *  - Crateras: pular por cima (+30). Cair dentro ou entrar
 *    rolando = batida. Rochas: atirar para a frente (+50) ou
 *    pular por cima; bater = perde um veiculo.
 *  - O tiro sai para a frente e para cima ao mesmo tempo.
 *    Discos voadores cruzam o ceu (+100) e soltam bombas.
 *  - Distancia vale pontos; cada setor (A, B, C...) rende
 *    bonus maior quanto mais rapido for atravessado. Setores
 *    seguintes: crateras mais largas, obstaculos mais juntos,
 *    discos e bombas mais frequentes. 3 veiculos, extra a
 *    cada 5000 pontos.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define IN_LEFT   1
#define IN_RIGHT  2
#define IN_JUMP   4
#define IN_DOWN   8
#define IN_FIRE   16

#define COL_GREEN   0           /* solo, mesas */
#define COL_YELLOW  1           /* veiculo, HUD, estrelas */
#define COL_BLUE    2           /* ceu, interior da cratera */
#define COL_RED     3           /* rochas, discos, alertas */

#define BUGGY_X     22
#define BUGGY_W     20
#define SECTOR_LEN  1600
#define MAXOBS      6
#define MAXBUL      4
#ifdef GR_MODE
/* GR: CG2 128x64, 2 KB de VRAM, porta 0x80 = 0x88 */
#define SCREEN_H    64
#define HUD_H       14
#define VIDEO_VAL   0x88
#define GROUND_Y    50
#define BUGGY_H     8
#define JUMP_VY     (-70)
#define GRAVITY     6
#define ROCK_H      5
#define CRATER_D    5
#define UFO_Y       24
#define UFO_H       5
#define MESA_MIN    4
#define MESA_RND    7
#define STAR_TOP    16
#define STAR_RND    16
#define BANNER_Y    18
#else
/* CG6: 128x192, 6 KB de VRAM, porta 0x80 = 0x98 */
#define SCREEN_H    192
#define HUD_H       24
#define VIDEO_VAL   0x98
#define GROUND_Y    166
#define BUGGY_H     13
#define JUMP_VY     (-132)
#define GRAVITY     11
#define ROCK_H      8
#define CRATER_D    9
#define UFO_Y       76
#define UFO_H       7
#define MESA_MIN    9
#define MESA_RND    18
#define STAR_TOP    27
#define STAR_RND    95
#define BANNER_Y    70
#endif

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* estado exposto (o smoke test le pelo .map) */
int buggy_y, buggy_y16;         /* topo do veiculo */
int vel_y;                      /* 1/16 px por quadro */
int on_ground;
int speed_level;                /* 0 lento 1 medio 2 rapido */
int scroll_dx;                  /* px por quadro */
int score;
int lives;
int sector;                     /* 1 = setor A */
int sector_dist;
int crashed;
int craters_jumped;
int rocks_shot;
int ufos_shot;
int shots_fired;
int spawn_in;
int ufo_in;
int ufo_active, ufo_x, ufo_y, ufo_base_y;
int bomb_active, bomb_x, bomb_y;
int obs_type[MAXOBS];           /* 0 livre 1 cratera 2 rocha */
int obs_x[MAXOBS], obs_w[MAXOBS];
int bul_active[MAXBUL], bul_x[MAXBUL], bul_y[MAXBUL];
int bul_dir[MAXBUL];            /* 0 frente 1 cima */
int invuln_frames;
int game_state;                 /* 0 titulo 1 jogo 2 batida 3 fim */
int control_joystick_mode;

static int hi_score;
static int frame_no;
static int next_extra;
static unsigned int rng_state;
static int sector_frames;
static int dist_acc;
static int fire_cool;
static int bomb_cool;
static int prev_input;
static int first_spawn;
static int obs_air[MAXOBS];
static int msg_timer;
static char msg_buf[20];

/* rect_fast em assembly, reaproveitado do Freeway v2 */
#asm
rect_set_pat:
    and 3
    ld b,a
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    ld (rect_pat),a
    ret

; span_small: retangulo pequeno com y/h ja validos; recorta so x.
; Entrada: span_x (dw, com sinal), span_y/w/h (db), rect_pat.
span_small:
    ld hl,(span_x)
    bit 7,h
    jr z,span_xok
    ld a,(span_w)
    ld e,a
    ld d,0
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld a,l
    ld (span_w),a
    ld hl,0
    ld (span_x),hl
span_xok:
    ld a,(span_x)
    cp 128
    ret nc
    ld b,a
    ld a,(span_w)
    or a
    ret z
    add a,b
    cp 129
    jr c,span_wok
    ld a,128
    sub b
    ld (span_w),a
span_wok:
    ld a,(span_x)
    ld b,a
    ld a,(span_w)
    add a,b
    dec a
    ld (span_x2),a
    ld a,b
    srl a
    srl a
    ld (span_bx),a
    ld a,(span_x2)
    srl a
    srl a
    ld c,a
    ld a,(span_bx)
    ld b,a
    ld a,c
    sub b
    ld (span_n),a
    ld a,(span_x)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m1tab
    add hl,de
    ld a,(hl)
    ld (rect_m1v),a
    ld a,(span_x2)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m2tab
    add hl,de
    ld a,(hl)
    ld (rect_m2v),a
    ld a,(rect_m1v)
    ld b,a
    cpl
    ld (rect_nm1),a
    ld a,(rect_pat)
    and b
    ld (rect_pat1),a
    ld a,(rect_m2v)
    ld b,a
    cpl
    ld (rect_nm2),a
    ld a,(rect_pat)
    and b
    ld (rect_pat2),a
    ld a,(rect_m1v)
    ld b,a
    ld a,(rect_m2v)
    and b
    ld b,a
    cpl
    ld (rect_nm),a
    ld a,(rect_pat)
    and b
    ld (rect_patm),a
    ld a,(span_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(span_bx)
    ld e,a
    ld d,0
    add hl,de
    ld a,(span_h)
    ld (span_rows),a
span_row:
    push hl
    ld a,(span_n)
    or a
    jr z,span_single
    ld a,(rect_nm1)
    and (hl)
    ld b,a
    ld a,(rect_pat1)
    or b
    ld (hl),a
    inc hl
    ld a,(span_n)
    dec a
    jr z,span_last
    ld b,a
    ld a,(rect_pat)
span_mid:
    ld (hl),a
    inc hl
    djnz span_mid
span_last:
    ld a,(rect_nm2)
    and (hl)
    ld b,a
    ld a,(rect_pat2)
    or b
    ld (hl),a
    jr span_next
span_single:
    ld a,(rect_nm)
    and (hl)
    ld b,a
    ld a,(rect_patm)
    or b
    ld (hl),a
span_next:
    pop hl
    ld de,32
    add hl,de
    ld a,(span_rows)
    dec a
    ld (span_rows),a
    jr nz,span_row
    ret
rect_pat: db 0
rect_pat1: db 0
rect_pat2: db 0
rect_patm: db 0
rect_m1v: db 0
rect_m2v: db 0
rect_nm1: db 0
rect_nm2: db 0
rect_nm: db 0
span_m1tab: db $FF,$3F,$0F,$03
span_m2tab: db $C0,$F0,$FC,$FF
span_x: dw 0
span_y: db 0
span_w: db 0
span_h: db 0
span_bx: db 0
span_x2: db 0
span_n: db 0
span_rows: db 0

_rect_fast:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    call rect_set_pat
    ld a,(ix+6)
    ld (span_h),a
    ld a,(ix+8)
    ld (span_w),a
    ld a,(ix+10)
    ld (span_y),a
    ld l,(ix+12)
    ld h,(ix+13)
    ld (span_x),hl
    pop ix
    jp span_small
#endasm
static void plot(int x, int y, unsigned char c)
{
    if (x >= 0 && x < 128 && y >= 0 && y < SCREEN_H)
        rect_fast(x, y, 1, 1, c);
}

/* ---------------- fonte 3x5 original ---------------- */
struct glyph { char ch; unsigned int bits; };
static const struct glyph font[] = {
    {' ', 0x0000}, {'0', 0x7B6F}, {'1', 0x2C97}, {'2', 0x73E7},
    {'3', 0x72CF}, {'4', 0x5BC9}, {'5', 0x79CF}, {'6', 0x79EF},
    {'7', 0x7292}, {'8', 0x7BEF}, {'9', 0x7BCF}, {'A', 0x2BED},
    {'B', 0x6BAE}, {'C', 0x3923}, {'D', 0x6B6E}, {'E', 0x79A7},
    {'F', 0x79A4}, {'G', 0x396B}, {'H', 0x5BED}, {'I', 0x7497},
    {'J', 0x126A}, {'K', 0x5BAD}, {'L', 0x4927}, {'M', 0x5FED},
    {'N', 0x5FFD}, {'O', 0x2B6A}, {'P', 0x6BA4}, {'Q', 0x2B73},
    {'R', 0x6BAD}, {'S', 0x388E}, {'T', 0x7492}, {'U', 0x5B6F},
    {'V', 0x5B6A}, {'W', 0x5B7D}, {'X', 0x5AAD}, {'Y', 0x5A92},
    {'Z', 0x72A7}, {'-', 0x01C0}, {'!', 0x2482}, {'+', 0x05D0},
    {':', 0x0410}, {'/', 0x12A4}, {'.', 0x0002}, {'<', 0x1511},
    {'>', 0x4454}, {0, 0}
};

static int dt_x, dt_y, dt_r, dt_col, dt_scale;
static unsigned int dt_mask;
static unsigned char dt_c;
static const char *dt_s;
static const struct glyph *dt_g;
static char dn_buf[8];
static int dn_i;

static void draw_text(int x, int y, const char *str,
                      unsigned char c, int scale)
{
    dt_x = x; dt_y = y; dt_s = str; dt_c = c; dt_scale = scale;
    for (; *dt_s; dt_s++) {
        dt_g = font;
        while (dt_g->ch && dt_g->ch != *dt_s) dt_g++;
        dt_mask = 0x4000;
        for (dt_r = 0; dt_r < 5; dt_r++)
            for (dt_col = 0; dt_col < 3; dt_col++, dt_mask >>= 1)
                if (dt_g->bits & dt_mask) {
                    if (dt_scale == 1)
                        plot(dt_x + dt_col, dt_y + dt_r, dt_c);
                    else
                        rect_fast(dt_x + dt_col * dt_scale,
                                  dt_y + dt_r * dt_scale,
                                  dt_scale, dt_scale, dt_c);
                }
        dt_x += dt_scale << 2;
    }
}

static void draw_text_c(int y, const char *str, unsigned char c,
                        int scale)
{
    draw_text((128 - ((int)strlen(str) * 4 * scale - scale)) >> 1,
              y, str, c, scale);
}

static void draw_num(int x, int y, int value, int digits,
                     unsigned char c)
{
    if (value < 0) value = 0;
    for (dn_i = digits - 1; dn_i >= 0; dn_i--) {
        dn_buf[dn_i] = (char)('0' + value % 10);
        value /= 10;
    }
    dn_buf[digits] = 0;
    draw_text(x, y, dn_buf, c, 1);
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Canal B: motor (periodo pela velocidade).
 * Ruido no canal C: explosao. Mixer 0x5C: IOA saida, IOB
 * entrada, tons A/B ligados, ruido so no C; a varredura da
 * matriz reescreve o mesmo valor, som e entrada nao brigam. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /* 1 tiro 2 explosao 3 pulo 4 fanfarra
                        5 acerto 6 pouso */

#define ay_write(reg, val) \
    do { z80_outp(0x20, (reg)); z80_outp(0x60, (val)); } while (0)

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2), (unsigned char)(period & 0xFF));
    ay_write((unsigned char)(chan * 2 + 1),
             (unsigned char)((period >> 8) & 0x0F));
    ay_write((unsigned char)(8 + chan), (unsigned char)vol);
}

static void ay_noise(int period, int vol)
{
    ay_write(6, (unsigned char)(period & 0x1F));
    ay_write(10, (unsigned char)vol);
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    sound_off();
}

static void sfx_start(int kind)
{
    if (sfx_frames > 0 && sfx_kind == 2 && kind != 2)
        return;
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 7 : (kind == 2) ? 36 :
                 (kind == 3) ? 12 : (kind == 4) ? 44 :
                 (kind == 5) ? 14 : 6;
}

static int sfx_period, sfx_vol;

static void sfx_tick(int dt, int engine)
{
    if (sfx_frames > 0) {
        sfx_period = 95; sfx_vol = 10;
        sfx_frames -= dt;
        if (sfx_kind == 1) {        /* tiro: zap descendente */
            sfx_period = 90 + (7 - sfx_frames) * 55; sfx_vol = 9;
        } else if (sfx_kind == 2) { /* explosao */
            sfx_period = 640 - sfx_frames * 13; sfx_vol = 12;
        } else if (sfx_kind == 3) { /* pulo: sobe */
            sfx_period = 420 - (12 - sfx_frames) * 26; sfx_vol = 8;
        } else if (sfx_kind == 4) { /* fanfarra do setor */
            static const int n4[6] = { 255, 191, 152, 127, 95, 95 };
            sfx_period = n4[(44 - sfx_frames) >> 3]; sfx_vol = 11;
        } else if (sfx_kind == 5) { /* acerto em rocha/disco */
            static const int n5[3] = { 152, 114, 76 };
            sfx_period = n5[(14 - sfx_frames) / 5]; sfx_vol = 10;
        } else {                    /* pouso: baque grave */
            sfx_period = 480; sfx_vol = 7;
        }
        ay_tone(0, sfx_frames <= 0 ? 0 : sfx_period,
                sfx_frames <= 0 ? 0 : sfx_vol);
    }
    if (sfx_kind == 2 && sfx_frames > 0)
        ay_noise(7, 13);
    else
        ay_noise(16, 0);
    if (engine && !(sfx_kind == 2 && sfx_frames > 0))
        ay_tone(1, 380 - scroll_dx * 80, 3);    /* motor */
    else
        ay_tone(1, 0, 0);
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
static unsigned char scan_line(unsigned char latch)
{
    z80_outp(0x20, 7);
    z80_outp(0x60, AY_MIXER);
    z80_outp(0x20, 14);
    z80_outp(0x60, latch);
    z80_outp(0x20, 15);
    return (unsigned char)~z80_inp(0x40);
}

static int input_fire_joy;
static int input_fire_key;
static int ri_input;
static unsigned char ri_y1;
static const unsigned char *ri_kp;

static int read_input(void)
{
    static const unsigned char keys[12] = {
        0x7F, 0x02, IN_LEFT,        /* O */
        0xFE, 0x04, IN_RIGHT,       /* P */
        0xDF, 0x02, IN_FIRE,        /* M */
        0xEF, 0x08, IN_FIRE         /* espaco */
    };
    ri_input = 0;
    ri_y1 = scan_line(0xFD);
    if (ri_y1 & 0x02) ri_input |= IN_JUMP;   /* joystick sobe ou I */
    if (ri_y1 & 0x04)                /* Q = desce do joystick */
        ri_input |= control_joystick_mode ? IN_DOWN : IN_JUMP;
    if (ri_y1 & 0x01) ri_input |= IN_DOWN;   /* A */
    if (ri_y1 & 0x08) ri_input |= IN_LEFT;   /* joystick esq ou Y */
    if (ri_y1 & 0x10) ri_input |= IN_RIGHT;  /* joystick dir ou 1 */
    input_fire_joy = (ri_y1 & 0x20) != 0;   /* fogo ou 9 */
    if (input_fire_joy) ri_input |= IN_FIRE;
    input_fire_key = 0;
    for (ri_kp = keys; ri_kp < keys + 12; ri_kp += 3)
        if (scan_line(ri_kp[0]) & ri_kp[1]) {
            ri_input |= ri_kp[2];
            if (ri_kp[2] == IN_FIRE)
                input_fire_key = 1;
        }
    return ri_input;
}

/* IRQ propria de 368 Hz, sem encadear a da ROM */
volatile unsigned int ticks;
static unsigned int next_frame;

extern void tick_isr(void);
#asm
_tick_isr:
    push    hl
    ld      hl, (_ticks)
    inc     hl
    ld      (_ticks), hl
    pop     hl
    ei
    reti
#endasm

static unsigned int fw_guard;
static unsigned int fw_now;
static int fw_dt;

/* espera o proximo quadro (~20 fps) e devolve quantos quadros
 * se passaram (1..3), para compensar a fisica pelo dt */
static int frame_wait(void)
{
    fw_guard = 0;
    fw_now = ticks;
    fw_dt = (int)(fw_now - next_frame) / 18;
    next_frame += 18;
    if ((int)(ticks - next_frame) > 18)
        next_frame = ticks;
    while ((int)(ticks - next_frame) < 0) {
        if (++fw_guard > 20000U) {
            next_frame = ticks;
            break;
        }
    }
    if (fw_dt < 1) fw_dt = 1;
    if (fw_dt > 3) fw_dt = 3;
    return fw_dt;
}

static int rnd(int n)               /* 0..n-1 */
{
    rng_state = rng_state * 25173U + 13849U;
    return (int)((rng_state >> 8) % (unsigned int)n);
}

/* ---------------- placar espelhado no modo de jogo ------- */
#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)

static void mirror_score(void)
{
    *MC_SCOREA = (unsigned char)(score / 10 > 255 ? 255 :
                                 score / 10);
    *MC_SCOREB = (unsigned char)(hi_score / 10 > 255 ? 255 :
                                 hi_score / 10);
}

static void set_msg(const char *s)
{
    strncpy(msg_buf, s, sizeof(msg_buf) - 1);
    msg_buf[sizeof(msg_buf) - 1] = 0;
    msg_timer = 55;
}

static void add_score(int pts)
{
    score += pts;
    if (score > 30000) score = 30000;
    if (score >= next_extra) {
        next_extra += 5000;
        if (lives < 5) lives++;
        set_msg("VIDA EXTRA!");
        sfx_start(4);
    }
    mirror_score();
}

/* ---------------- cenario: mesas, estrelas, pedrinhas ----
 * Fundo procedural em parallax: mesas verdes ao longe rolam
 * 1 px a cada 3 quadros, estrelas 1 px a cada 6, pedrinhas
 * do solo na velocidade do veiculo. Tudo desenho original. */
#define NMESA 6
#define NSTAR 18
#define NPEB  12
static int mesa_x[NMESA], mesa_w[NMESA], mesa_h[NMESA];
static unsigned char star_x[NSTAR], star_y[NSTAR];
static signed char peb_x[NPEB];
static unsigned char peb_y[NPEB];
static int bg_i, bg_j;

static void init_background(void)
{
    for (bg_i = 0; bg_i < NMESA; bg_i++) {
        mesa_x[bg_i] = bg_i * 24 + rnd(10);
        mesa_w[bg_i] = 16 + rnd(18);
        mesa_h[bg_i] = MESA_MIN + rnd(MESA_RND);
    }
    for (bg_i = 0; bg_i < NSTAR; bg_i++) {
        star_x[bg_i] = rnd(128);
        star_y[bg_i] = STAR_TOP + rnd(STAR_RND);
    }
    for (bg_i = 0; bg_i < NPEB; bg_i++) {
        peb_x[bg_i] = rnd(128);
        peb_y[bg_i] = GROUND_Y + 3 + rnd(SCREEN_H - GROUND_Y - 5);
    }
}

static int eb_x, eb_y, eb_w, eb_h, eb_x2, eb_y2, eb_i;
static int eb_ix, eb_iy, eb_iw, eb_ih;

/* apaga um retangulo repintando o fundo procedural (ceu, solo,
 * linha da superficie, mesas, estrelas e pedrinhas dentro dele) */
static void erase_bg(int x, int y, int w, int h)
{
    eb_x = x; eb_y = y; eb_w = w; eb_h = h;
    if (eb_y < HUD_H) { eb_h -= HUD_H - eb_y; eb_y = HUD_H; }
    if (eb_y + eb_h > SCREEN_H) eb_h = SCREEN_H - eb_y;
    if (eb_h <= 0 || eb_w <= 0)
        return;
    eb_x2 = eb_x + eb_w;
    eb_y2 = eb_y + eb_h;
    if (eb_y < GROUND_Y)
        rect_fast(eb_x, eb_y, eb_w,
                  (eb_y2 < GROUND_Y ? eb_y2 : GROUND_Y) - eb_y,
                  COL_BLUE);
    if (eb_y2 > GROUND_Y)
        rect_fast(eb_x, eb_y > GROUND_Y ? eb_y : GROUND_Y, eb_w,
                  eb_y2 - (eb_y > GROUND_Y ? eb_y : GROUND_Y),
                  COL_GREEN);
    if (eb_y <= GROUND_Y && eb_y2 > GROUND_Y)
        rect_fast(eb_x, GROUND_Y, eb_w, 1, COL_YELLOW);
    if (eb_y < GROUND_Y && eb_y2 > GROUND_Y - 30)
    for (eb_i = 0; eb_i < NMESA; eb_i++) {  /* mesas dentro */
        if (mesa_x[eb_i] + mesa_w[eb_i] <= eb_x ||
            mesa_x[eb_i] >= eb_x2)
            continue;
        eb_ix = mesa_x[eb_i] > eb_x ? mesa_x[eb_i] : eb_x;
        eb_iy = GROUND_Y - mesa_h[eb_i] > eb_y ?
                GROUND_Y - mesa_h[eb_i] : eb_y;
        eb_iw = (mesa_x[eb_i] + mesa_w[eb_i] < eb_x2 ?
                 mesa_x[eb_i] + mesa_w[eb_i] : eb_x2) - eb_ix;
        eb_ih = (GROUND_Y < eb_y2 ? GROUND_Y : eb_y2) - eb_iy;
        if (eb_iw > 0 && eb_ih > 0)
            rect_fast(eb_ix, eb_iy, eb_iw, eb_ih, COL_GREEN);
    }
    if (eb_y < STAR_TOP + STAR_RND && eb_y2 > STAR_TOP)
    for (eb_i = 0; eb_i < NSTAR; eb_i++)
        if (star_x[eb_i] >= eb_x && star_x[eb_i] < eb_x2 &&
            star_y[eb_i] >= eb_y && star_y[eb_i] < eb_y2)
            plot(star_x[eb_i], star_y[eb_i], COL_YELLOW);
    if (eb_y2 > GROUND_Y)
    for (eb_i = 0; eb_i < NPEB; eb_i++)
        if (peb_x[eb_i] >= eb_x && peb_x[eb_i] < eb_x2 &&
            peb_y[eb_i] >= eb_y && peb_y[eb_i] < eb_y2)
            rect_fast(peb_x[eb_i], peb_y[eb_i], 2, 1, COL_YELLOW);
}

static void draw_scene(void)
{
    rect_fast(0, HUD_H, 128, SCREEN_H - HUD_H, COL_BLUE);
    for (bg_i = 0; bg_i < NSTAR; bg_i++)
        plot(star_x[bg_i], star_y[bg_i], COL_YELLOW);
    /* Terra no ceu, desenho proprio */
#ifdef GR_MODE
    rect_fast(108, 17, 12, 2, COL_GREEN);
    rect_fast(106, 19, 16, 2, COL_GREEN);
    rect_fast(110, 18, 4, 1, COL_YELLOW);
#else
    rect_fast(104, 34, 14, 3, COL_GREEN);
    rect_fast(102, 37, 18, 5, COL_GREEN);
    rect_fast(104, 42, 14, 3, COL_GREEN);
    rect_fast(107, 36, 5, 3, COL_YELLOW);
#endif
    for (bg_i = 0; bg_i < NMESA; bg_i++)
        rect_fast(mesa_x[bg_i], GROUND_Y - mesa_h[bg_i],
                  mesa_w[bg_i], mesa_h[bg_i], COL_GREEN);
    rect_fast(0, GROUND_Y, 128, SCREEN_H - GROUND_Y, COL_GREEN);
    rect_fast(0, GROUND_Y, 128, 1, COL_YELLOW);
    for (bg_i = 0; bg_i < NPEB; bg_i++)
        rect_fast(peb_x[bg_i], peb_y[bg_i], 2, 1, COL_YELLOW);
}

/* rola o fundo em parallax; chamado depois de apagar os
 * objetos moveis e antes de redesenha-los */
static int mesa_phase, star_phase, peb_phase;

static void scroll_background(void)
{
    if ((frame_no & 31) == 0) {
#ifdef GR_MODE
        rect_fast(108, 17, 12, 2, COL_GREEN);
        rect_fast(106, 19, 16, 2, COL_GREEN);
        rect_fast(110, 18, 4, 1, COL_YELLOW);
#else
        rect_fast(104, 34, 14, 3, COL_GREEN);
        rect_fast(102, 37, 18, 5, COL_GREEN);
        rect_fast(104, 42, 14, 3, COL_GREEN);
        rect_fast(107, 36, 5, 3, COL_YELLOW);
#endif
    }
    if (++mesa_phase >= 3) mesa_phase = 0;
    if (++star_phase >= 6) star_phase = 0;
    peb_phase ^= 1;
    for (bg_i = 0; bg_i < NMESA; bg_i++) {
        if (bg_i != mesa_phase && bg_i != mesa_phase + 3)
            continue;
        /* apaga a coluna da direita repintando o fundo (outra
         * mesa atras continua), desenha a da esquerda */
        mesa_w[bg_i]--;
        erase_bg(mesa_x[bg_i] + mesa_w[bg_i],
                 GROUND_Y - mesa_h[bg_i], 1, mesa_h[bg_i]);
        mesa_w[bg_i]++;
        mesa_x[bg_i]--;
        if (mesa_x[bg_i] + mesa_w[bg_i] < 0) {
            mesa_x[bg_i] = 128;
            mesa_w[bg_i] = 16 + rnd(18);
            mesa_h[bg_i] = MESA_MIN + rnd(MESA_RND);
        }
        rect_fast(mesa_x[bg_i], GROUND_Y - mesa_h[bg_i],
                  1, mesa_h[bg_i], COL_GREEN);
    }
    for (bg_i = 0; bg_i < NSTAR; bg_i++) {
        if (bg_i != star_phase && bg_i != star_phase + 6 &&
            bg_i != star_phase + 12)
            continue;
            plot(star_x[bg_i], star_y[bg_i], COL_BLUE);
            star_x[bg_i]--;
            if (star_x[bg_i] < 0) {
                star_x[bg_i] = 127;
                star_y[bg_i] = STAR_TOP + rnd(STAR_RND);
            }
            plot(star_x[bg_i], star_y[bg_i], COL_YELLOW);
    }
    for (bg_i = peb_phase; bg_i < NPEB; bg_i += 2) {
        rect_fast(peb_x[bg_i], peb_y[bg_i], 2, 1, COL_GREEN);
        peb_x[bg_i] -= scroll_dx << 1;
        if (peb_x[bg_i] < -2) {
            peb_x[bg_i] = 124 + rnd(3);
            peb_y[bg_i] = GROUND_Y + 3 +
                          rnd(SCREEN_H - GROUND_Y - 5);
        }
        rect_fast(peb_x[bg_i], peb_y[bg_i], 2, 1, COL_YELLOW);
    }
}

/* ---------------- desenhos dos objetos (originais) ------- */
static int dr_i, dr_inset;

static void draw_crater(int x, int w)
{
    for (dr_i = 0; dr_i < CRATER_D; dr_i += CRATER_D > 5 ? 2 : 1) {
        dr_inset = dr_i - (dr_i >> 2);
        if (w - 2 * dr_inset > 2)
            rect_fast(x + dr_inset, GROUND_Y + dr_i,
                      w - 2 * dr_inset,
                      dr_i + 2 <= CRATER_D && CRATER_D > 5 ? 2 : 1,
                      COL_BLUE);
    }
    rect_fast(x, GROUND_Y - 1, 3, 1, COL_YELLOW);   /* bordas */
    rect_fast(x + w - 3, GROUND_Y - 1, 3, 1, COL_YELLOW);
    plot(x + (w >> 1), GROUND_Y + CRATER_D - 2, COL_RED);
}

static void draw_rock(int x, int w)
{
    for (dr_i = 0; dr_i < ROCK_H; dr_i += ROCK_H > 5 ? 2 : 1) {
        dr_inset = (ROCK_H - 1 - dr_i) >> 2;
        rect_fast(x + dr_inset, GROUND_Y - ROCK_H + dr_i,
                  w - 2 * dr_inset,
                  dr_i + 2 <= ROCK_H && ROCK_H > 5 ? 2 : 1,
                  COL_RED);
    }
    rect_fast(x + 2, GROUND_Y - ROCK_H + 1, 3, 1, COL_YELLOW);
    plot(x + w - 3, GROUND_Y - 2, COL_BLUE);        /* fenda */
}

static void draw_buggy(int x, int y)
{
#ifdef GR_MODE
    rect_fast(x + 5, y, 8, 3, COL_YELLOW);          /* cabine */
    rect_fast(x + 7, y + 1, 5, 1, COL_BLUE);        /* janela */
    rect_fast(x + 1, y + 3, 17, 2, COL_YELLOW);     /* corpo */
    rect_fast(x + 1, y + 4, 17, 1, COL_RED);        /* faixa */
    rect_fast(x + 18, y + 3, 3, 1, COL_YELLOW);     /* canhao */
    rect_fast(x + 14, y - 2, 2, 2, COL_YELLOW);     /* canhao cima */
    plot(x + 4, y - 1, COL_YELLOW);                 /* antena */
    for (dr_i = 0; dr_i < 3; dr_i++) {              /* rodas */
        rect_fast(x + dr_i * 7, y + 5, 5, 3, COL_BLUE);
        plot(x + dr_i * 7 + 2, y + 6, COL_YELLOW);
        plot(x + dr_i * 7 + ((frame_no >> 2) & 1 ? 1 : 3),
             y + 5, COL_YELLOW);
    }
#else
    rect_fast(x + 5, y + 1, 8, 5, COL_YELLOW);      /* cabine */
    rect_fast(x + 7, y + 2, 5, 3, COL_BLUE);        /* janela */
    rect_fast(x + 1, y + 6, 17, 4, COL_YELLOW);     /* corpo */
    rect_fast(x + 1, y + 8, 17, 1, COL_RED);        /* faixa */
    rect_fast(x + 18, y + 7, 4, 2, COL_YELLOW);     /* canhao */
    plot(x + 21, y + 7, COL_RED);
    rect_fast(x + 14, y - 3, 2, 4, COL_YELLOW);     /* canhao cima */
    plot(x + 4, y - 2, COL_YELLOW);                 /* antena */
    rect_fast(x + 2, y + 10, 2, 1, COL_YELLOW);     /* suportes */
    rect_fast(x + 9, y + 10, 2, 1, COL_YELLOW);
    rect_fast(x + 16, y + 10, 2, 1, COL_YELLOW);
    for (dr_i = 0; dr_i < 3; dr_i++) {              /* rodas */
        rect_fast(x + dr_i * 7, y + 9, 5, 4, COL_BLUE);
        plot(x + dr_i * 7 + 2, y + 10, COL_YELLOW);
        plot(x + dr_i * 7 + ((frame_no >> 2) & 1 ? 1 : 3),
             y + 9, COL_YELLOW);
    }
#endif
}

static void draw_ufo(int x, int y)
{
#ifdef GR_MODE
    rect_fast(x + 5, y, 6, 2, COL_YELLOW);          /* cupula */
    rect_fast(x, y + 2, 16, 2, COL_RED);            /* disco */
    rect_fast(x + 4, y + 4, 8, 1, COL_YELLOW);
    plot(x + 3, y + 2, (frame_no & 4) ? COL_YELLOW : COL_BLUE);
    plot(x + 12, y + 2, (frame_no & 4) ? COL_BLUE : COL_YELLOW);
#else
    rect_fast(x + 5, y, 6, 3, COL_YELLOW);          /* cupula */
    rect_fast(x + 7, y + 1, 2, 1, COL_BLUE);
    rect_fast(x, y + 3, 16, 2, COL_RED);            /* disco */
    rect_fast(x + 4, y + 5, 8, 2, COL_YELLOW);
    plot(x + 3, y + 3, (frame_no & 4) ? COL_YELLOW : COL_BLUE);
    plot(x + 12, y + 3, (frame_no & 4) ? COL_BLUE : COL_YELLOW);
#endif
}

static void explosion(int x, int y)
{
    static const int sparks[12] = {
        -6, -4, -3, -7, 0, -8, 4, -6, 7, -3, 8, 1
    };
    rect_fast(x + 2, y + 2, 16, BUGGY_H - 4, COL_RED);
    rect_fast(x + 6, y, 8, BUGGY_H, COL_YELLOW);
    for (dr_i = 0; dr_i < 6; dr_i++)
        plot(x + 10 + sparks[dr_i * 2], y + 6 + sparks[dr_i * 2 + 1],
             COL_RED);
}

/* ---------------- HUD ---------------- */
static int hud_i;
static int hud_last_score, hud_last_sector, hud_last_lives;
static int hud_last_speed, hud_last_msg;
static char hud_buf[4];

static void draw_hud_frame(void)
{
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
#ifdef GR_MODE
    draw_text(2, 1, "PONTOS", COL_YELLOW, 1);
    draw_text(58, 1, "SETOR", COL_YELLOW, 1);
    draw_text(2, 8, "VEL", COL_YELLOW, 1);
#else
    draw_text(2, 2, "PONTOS", COL_YELLOW, 1);
    draw_text(58, 2, "SETOR", COL_YELLOW, 1);
    draw_text(2, 11, "VEL", COL_YELLOW, 1);
    draw_text(58, 11, "RECORDE", COL_GREEN, 1);
    draw_num(88, 11, hi_score, 5, COL_GREEN);
#endif
    hud_last_score = hud_last_sector = hud_last_lives = -1;
    hud_last_speed = hud_last_msg = -1;
}

static void draw_hud(void)
{
#ifdef GR_MODE
    if (score != hud_last_score) {
        hud_last_score = score;
        rect_fast(26, 1, 22, 5, COL_BLUE);
        draw_num(26, 1, score, 5, COL_YELLOW);
    }
    if (sector != hud_last_sector) {
        hud_last_sector = sector;
        hud_buf[0] = (char)('A' + (sector - 1) % 26);
        hud_buf[1] = 0;
        rect_fast(80, 1, 6, 5, COL_BLUE);
        draw_text(80, 1, hud_buf, COL_RED, 1);
    }
    if (lives != hud_last_lives) {
        hud_last_lives = lives;
        rect_fast(96, 1, 30, 5, COL_BLUE);
        for (hud_i = 0; hud_i < lives && hud_i < 5; hud_i++) {
            rect_fast(96 + hud_i * 6, 2, 5, 2, COL_YELLOW);
            rect_fast(96 + hud_i * 6, 4, 2, 1, COL_BLUE);
            rect_fast(99 + hud_i * 6, 4, 2, 1, COL_BLUE);
        }
    }
    if (speed_level != hud_last_speed) {
        hud_last_speed = speed_level;
        rect_fast(14, 8, 26, 5, COL_GREEN);
        rect_fast(14, 8, 8 + speed_level * 9, 5,
                  speed_level == 2 ? COL_RED : COL_YELLOW);
    }
    hud_i = msg_timer > 0 ? 1 : 0;
    if (hud_i != hud_last_msg) {
        hud_last_msg = hud_i;
        rect_fast(44, 8, 82, 5, COL_BLUE);
        if (hud_i)
            draw_text(44, 8, msg_buf, COL_GREEN, 1);
    }
#else
    if (score != hud_last_score) {
        hud_last_score = score;
        rect_fast(26, 2, 22, 5, COL_BLUE);
        draw_num(26, 2, score, 5, COL_YELLOW);
    }
    if (sector != hud_last_sector) {
        hud_last_sector = sector;
        hud_buf[0] = (char)('A' + (sector - 1) % 26);
        hud_buf[1] = 0;
        rect_fast(80, 2, 6, 5, COL_BLUE);
        draw_text(80, 2, hud_buf, COL_RED, 1);
    }
    if (lives != hud_last_lives) {
        hud_last_lives = lives;
        rect_fast(96, 2, 30, 5, COL_BLUE);
        for (hud_i = 0; hud_i < lives && hud_i < 5; hud_i++) {
            rect_fast(96 + hud_i * 6, 3, 5, 2, COL_YELLOW);
            rect_fast(96 + hud_i * 6, 5, 2, 1, COL_BLUE);
            rect_fast(99 + hud_i * 6, 5, 2, 1, COL_BLUE);
        }
    }
    if (speed_level != hud_last_speed) {
        hud_last_speed = speed_level;
        rect_fast(14, 11, 26, 5, COL_GREEN);
        rect_fast(14, 11, 8 + speed_level * 9, 5,
                  speed_level == 2 ? COL_RED : COL_YELLOW);
    }
    hud_i = msg_timer > 0 ? 1 : 0;
    if (hud_i != hud_last_msg) {
        hud_last_msg = hud_i;
        rect_fast(2, 18, 100, 5, COL_BLUE);
        if (hud_i)
            draw_text(2, 18, msg_buf, COL_GREEN, 1);
    }
#endif
}

/* ---------------- logica do jogo ---------------- */
static int pl_input, pl_dt, pl_step, pl_i, pl_j;
static int pl_crash;
static int bomb_vy16;
static int flash_x, flash_timer, flash_drawn;
static int drawn_buggy_y, drawn_ufo_x, drawn_ufo_y;
static int drawn_phase, buggy_dirty;
static int drawn_bomb_x, drawn_bomb_y;

static int wheel_in_crater(void)
{
    for (pl_i = 0; pl_i < MAXOBS; pl_i++)
        if (obs_type[pl_i] == 1 &&
            ((BUGGY_X + 3 >= obs_x[pl_i] + 3 &&
              BUGGY_X + 3 < obs_x[pl_i] + obs_w[pl_i] - 3) ||
             (BUGGY_X + 16 >= obs_x[pl_i] + 3 &&
              BUGGY_X + 16 < obs_x[pl_i] + obs_w[pl_i] - 3)))
            return 1;
    return 0;
}

static void spawn_obstacle(void)
{
    for (pl_i = 0; pl_i < MAXOBS; pl_i++)
        if (!obs_type[pl_i])
            break;
    if (pl_i >= MAXOBS)
        return;
    if (first_spawn || rnd(100) < 55) {     /* cratera */
        obs_type[pl_i] = 1;
        obs_w[pl_i] = 20 + rnd(9 + sector * 2 > 17 ? 17 :
                               9 + sector * 2);
    } else {                                /* rocha */
        obs_type[pl_i] = 2;
        obs_w[pl_i] = 9 + rnd(5);
    }
    first_spawn = 0;
    obs_x[pl_i] = 130;
    obs_air[pl_i] = 0;
    spawn_in = 108 - sector * 3;
    if (spawn_in < 74) spawn_in = 74;
    spawn_in += rnd(46);
}

static void fire_bullets(void)
{
    if (fire_cool > 0)
        return;
    fire_cool = 9;
    shots_fired++;
    for (pl_i = 0; pl_i < MAXBUL; pl_i++)      /* frente */
        if (!bul_active[pl_i]) {
            bul_active[pl_i] = 1;
            bul_dir[pl_i] = 0;
            bul_x[pl_i] = BUGGY_X + BUGGY_W + 1;
#ifdef GR_MODE
            bul_y[pl_i] = buggy_y + 3;
#else
            bul_y[pl_i] = buggy_y + 7;
#endif
            break;
        }
    for (pl_i = 0; pl_i < MAXBUL; pl_i++)      /* cima */
        if (!bul_active[pl_i]) {
            bul_active[pl_i] = 1;
            bul_dir[pl_i] = 1;
            bul_x[pl_i] = BUGGY_X + 14;
            bul_y[pl_i] = buggy_y - 5;
            break;
        }
    sfx_start(1);
}

static void sector_bonus(void)
{
    pl_j = (920 - sector_frames) / 5;
    if (pl_j < 0) pl_j = 0;
    if (pl_j > 200) pl_j = 200;
    pl_j = (pl_j / 10) * 10;
    sector++;
    sector_dist -= SECTOR_LEN;
    sector_frames = 0;
    add_score(pl_j);
    /* mensagem "SETOR B +70" montada a mao */
    strcpy(msg_buf, "SETOR ");
    msg_buf[6] = (char)('A' + (sector - 1) % 26);
    msg_buf[7] = ' ';
    msg_buf[8] = '+';
    msg_buf[9] = (char)('0' + pl_j / 100);
    msg_buf[10] = (char)('0' + (pl_j / 10) % 10);
    msg_buf[11] = '0';
    msg_buf[12] = 0;
    msg_timer = 70;
    hud_last_msg = -1;
    sfx_start(4);
}

/* um passo de fisica/mundo; poe pl_crash se bateu */
static void update_world(void)
{
    sector_frames++;
    if (fire_cool > 0) fire_cool--;
    if (bomb_cool > 0) bomb_cool--;
    if (invuln_frames > 0) invuln_frames--;
    if (msg_timer > 0) msg_timer--;

    /* distancia e setor */
    dist_acc += scroll_dx;
    if (dist_acc >= 32) {
        dist_acc -= 32;
        add_score(10);
    }
    sector_dist += scroll_dx;
    if (sector_dist >= SECTOR_LEN)
        sector_bonus();

    /* pulo e gravidade */
    if (!on_ground) {
        vel_y += GRAVITY;
        buggy_y16 += vel_y;
        if (buggy_y16 >= (GROUND_Y - BUGGY_H) << 4) {
            buggy_y16 = (GROUND_Y - BUGGY_H) << 4;
            vel_y = 0;
            on_ground = 1;
            if (wheel_in_crater())
                pl_crash = 1;       /* pousou dentro da cratera */
            else
                sfx_start(6);
        }
    }
    buggy_y = buggy_y16 >> 4;

    /* obstaculos rolam */
    spawn_in -= scroll_dx;
    if (spawn_in <= 0)
        spawn_obstacle();
    for (pl_i = 0; pl_i < MAXOBS; pl_i++) {
        if (!obs_type[pl_i])
            continue;
        obs_x[pl_i] -= scroll_dx;
        if (obs_x[pl_i] + obs_w[pl_i] < 0) {
            obs_type[pl_i] = 0;
            continue;
        }
        if (obs_type[pl_i] == 1) {
            if (!on_ground &&
                obs_x[pl_i] < BUGGY_X + BUGGY_W &&
                obs_x[pl_i] + obs_w[pl_i] > BUGGY_X)
                obs_air[pl_i] = 1;
            if (obs_air[pl_i] &&
                obs_x[pl_i] + obs_w[pl_i] < BUGGY_X) {
                obs_air[pl_i] = 0;
                craters_jumped++;
                add_score(30);
            }
        }
    }
    if (on_ground && wheel_in_crater())
        pl_crash = 1;               /* entrou rolando na cratera */

    /* rocha contra o veiculo */
    if (!pl_crash && invuln_frames == 0)
        for (pl_i = 0; pl_i < MAXOBS; pl_i++)
            if (obs_type[pl_i] == 2 &&
                obs_x[pl_i] < BUGGY_X + BUGGY_W - 2 &&
                obs_x[pl_i] + obs_w[pl_i] > BUGGY_X + 2 &&
                buggy_y + BUGGY_H > GROUND_Y - ROCK_H + 2)
                pl_crash = 1;

    /* disco voador */
    if (!ufo_active) {
        if (--ufo_in <= 0) {
            ufo_active = 1;
            ufo_x = 130;
            ufo_base_y = UFO_Y + rnd(9) - 4;
            bomb_cool = 50;
        }
    } else {
        static const int bob[8] = { 0, 1, 2, 1, 0, -1, -2, -1 };
        ufo_x -= 1;
        ufo_y = ufo_base_y + bob[(frame_no >> 2) & 7];
        if (ufo_x < -18) {
            ufo_active = 0;
            ufo_in = 420 - sector * 30;
            if (ufo_in < 200) ufo_in = 200;
            ufo_in += rnd(240);
        } else if (!bomb_active && bomb_cool == 0 &&
                   ufo_x > BUGGY_X + 6 && ufo_x < 112 &&
                   rnd(100) < 3 + sector) {
            bomb_active = 1;
            bomb_x = ufo_x + 7;
            bomb_y = ufo_y + UFO_H;
            bomb_vy16 = 8;
            bomb_cool = 90;
        }
    }

    /* bomba */
    if (bomb_active) {
        bomb_vy16 += 6;
        bomb_y += bomb_vy16 >> 4;
        bomb_x -= 1;
        if (bomb_y >= GROUND_Y - 3) {
            bomb_active = 0;
            sfx_start(6);
            flash_x = bomb_x;
            flash_timer = 6;
        } else if (invuln_frames == 0 &&
                   bomb_x + 2 > BUGGY_X && bomb_x < BUGGY_X + BUGGY_W &&
                   bomb_y + 3 > buggy_y && bomb_y < buggy_y + BUGGY_H)
            pl_crash = 1;
    }

    /* tiros */
    for (pl_i = 0; pl_i < MAXBUL; pl_i++) {
        if (!bul_active[pl_i])
            continue;
        if (bul_dir[pl_i] == 0)
            bul_x[pl_i] += 5;
        else
#ifdef GR_MODE
            bul_y[pl_i] -= 5;
#else
            bul_y[pl_i] -= 7;
#endif
        if (bul_x[pl_i] > 127 || bul_y[pl_i] < HUD_H) {
            bul_active[pl_i] = 0;
            continue;
        }
        if (ufo_active &&
            bul_x[pl_i] >= ufo_x && bul_x[pl_i] < ufo_x + 16 &&
            bul_y[pl_i] >= ufo_y && bul_y[pl_i] < ufo_y + UFO_H) {
            bul_active[pl_i] = 0;
            ufo_active = 0;
            ufo_in = 420 - sector * 30;
            if (ufo_in < 200) ufo_in = 200;
            ufo_in += rnd(240);
            ufos_shot++;
            add_score(100);
            sfx_start(5);
            continue;
        }
        for (pl_j = 0; pl_j < MAXOBS; pl_j++)
            if (obs_type[pl_j] == 2 &&
                bul_x[pl_i] >= obs_x[pl_j] &&
                bul_x[pl_i] < obs_x[pl_j] + obs_w[pl_j] &&
                bul_y[pl_i] >= GROUND_Y - ROCK_H &&
                bul_y[pl_i] < GROUND_Y) {
                bul_active[pl_i] = 0;
                obs_type[pl_j] = 0;
                rocks_shot++;
                add_score(50);
                sfx_start(5);
                break;
            }
    }
}

/* apaga os objetos moveis nas posicoes desenhadas */
static void erase_objects(void)
{
    /* veiculo parado no solo so redesenha quando a roda gira,
     * pisca invulneravel ou algo apagado passa por ele */
    buggy_dirty = !on_ground || buggy_y != drawn_buggy_y ||
                  ((frame_no >> 2) & 1) != drawn_phase ||
                  invuln_frames > 0;
    if (!buggy_dirty)
        for (pl_i = 0; pl_i < MAXOBS; pl_i++)
            if (obs_type[pl_i] && obs_x[pl_i] < BUGGY_X + BUGGY_W + 4 &&
                obs_x[pl_i] + obs_w[pl_i] > BUGGY_X - 2)
                buggy_dirty = 1;
    if (buggy_dirty)
        erase_bg(BUGGY_X - 1, drawn_buggy_y - 3, BUGGY_W + 4,
                 BUGGY_H + 3);
    for (pl_i = 0; pl_i < MAXOBS; pl_i++)
        if (obs_x[pl_i] > 127 || obs_x[pl_i] + obs_w[pl_i] < 0)
            continue;
        else if (obs_type[pl_i] == 1)
            erase_bg(obs_x[pl_i] - 1, GROUND_Y - 1,
                     obs_w[pl_i] + 2, CRATER_D + 1);
        else if (obs_type[pl_i] == 2)
            erase_bg(obs_x[pl_i] - 1, GROUND_Y - ROCK_H,
                     obs_w[pl_i] + 2, ROCK_H);
    if (ufo_active)
        erase_bg(drawn_ufo_x - 1, drawn_ufo_y - 1, 18, UFO_H + 2);
    if (bomb_active)
        erase_bg(drawn_bomb_x - 1, drawn_bomb_y - 1, 5, 6);
    for (pl_i = 0; pl_i < MAXBUL; pl_i++)
        if (bul_active[pl_i])
            erase_bg(bul_x[pl_i] - 1, bul_y[pl_i] - 1,
                     bul_dir[pl_i] ? 3 : 7, bul_dir[pl_i] ? 7 : 3);
    if (flash_drawn) {
        erase_bg(flash_x - 2, GROUND_Y - 6, 7, 6);
        flash_drawn = 0;
    }
}

static void draw_objects(void)
{
    for (pl_i = 0; pl_i < MAXOBS; pl_i++)
        if (obs_x[pl_i] > 127 || obs_x[pl_i] + obs_w[pl_i] < 0)
            continue;
        else if (obs_type[pl_i] == 1)
            draw_crater(obs_x[pl_i], obs_w[pl_i]);
        else if (obs_type[pl_i] == 2)
            draw_rock(obs_x[pl_i], obs_w[pl_i]);
    if (bomb_active) {
        rect_fast(bomb_x, bomb_y, 2, 3, COL_RED);
        plot(bomb_x, bomb_y - 1, COL_YELLOW);
        drawn_bomb_x = bomb_x;
        drawn_bomb_y = bomb_y;
    }
    for (pl_i = 0; pl_i < MAXBUL; pl_i++)
        if (bul_active[pl_i])
            if (bul_dir[pl_i] == 0) {
                rect_fast(bul_x[pl_i], bul_y[pl_i], 4, 1,
                          COL_YELLOW);
                plot(bul_x[pl_i] + 4, bul_y[pl_i], COL_RED);
            } else {
                rect_fast(bul_x[pl_i], bul_y[pl_i], 1, 4,
                          COL_YELLOW);
                plot(bul_x[pl_i], bul_y[pl_i] - 1, COL_RED);
            }
    if (ufo_active) {
        draw_ufo(ufo_x, ufo_y);
        drawn_ufo_x = ufo_x;
        drawn_ufo_y = ufo_y;
    }
    if (flash_timer > 0) {          /* explosao da bomba no solo */
        rect_fast(flash_x - 2, GROUND_Y - 4, 7, 4, COL_RED);
        rect_fast(flash_x, GROUND_Y - 6, 3, 2, COL_YELLOW);
        flash_timer--;
        flash_drawn = 1;
    }
    /* invulneravel apos renascer: pisca */
    if (buggy_dirty && (invuln_frames == 0 || (frame_no & 4)))
        draw_buggy(BUGGY_X, buggy_y);
    drawn_buggy_y = buggy_y;
    drawn_phase = (frame_no >> 2) & 1;
}

static void reset_run(int fresh)
{
    for (pl_i = 0; pl_i < MAXOBS; pl_i++)
        obs_type[pl_i] = 0;
    for (pl_i = 0; pl_i < MAXBUL; pl_i++)
        bul_active[pl_i] = 0;
    ufo_active = 0;
    bomb_active = 0;
    flash_timer = 0;
    flash_drawn = 0;
    buggy_y16 = (GROUND_Y - BUGGY_H) << 4;
    buggy_y = GROUND_Y - BUGGY_H;
    vel_y = 0;
    on_ground = 1;
    speed_level = 1;
    scroll_dx = 2;
    fire_cool = 0;
    spawn_in = fresh ? 120 : 170;
    ufo_in = 300;
    invuln_frames = fresh ? 0 : 70;
    prev_input = 0xFFFF;
    drawn_buggy_y = buggy_y;
    drawn_phase = -1;
    buggy_dirty = 1;
    drawn_ufo_x = drawn_bomb_x = -20;
    drawn_ufo_y = drawn_bomb_y = HUD_H;
    draw_hud_frame();
    draw_scene();
    draw_objects();
    draw_hud();
}

/* partida inteira; devolve quando acabam os veiculos */
static void play_game(void)
{
    score = 0;
    lives = 3;
    sector = 1;
    sector_dist = 0;
    sector_frames = 0;
    dist_acc = 0;
    crashed = 0;
    craters_jumped = 0;
    rocks_shot = 0;
    ufos_shot = 0;
    shots_fired = 0;
    next_extra = 5000;
    first_spawn = 1;
    msg_timer = 0;
    mirror_score();
    game_state = 1;
    reset_run(1);
    set_msg("SETOR A - BOA PATRULHA!");
    hud_last_msg = -1;

    while (lives > 0) {
        pl_dt = frame_wait();
        frame_no++;
        pl_input = read_input();
        speed_level = (pl_input & IN_LEFT) || (pl_input & IN_DOWN)
                      ? 0 : (pl_input & IN_RIGHT) ? 2 : 1;
        scroll_dx = speed_level + 1;
        if ((pl_input & IN_JUMP) && !(prev_input & IN_JUMP) &&
            on_ground) {
            on_ground = 0;
            vel_y = JUMP_VY;
            sfx_start(3);
        }
        if (pl_input & IN_FIRE)
            fire_bullets();
        prev_input = pl_input;

        erase_objects();
        pl_crash = 0;
        for (pl_step = 0; pl_step < pl_dt && !pl_crash; pl_step++)
            update_world();
        scroll_background();
        if (pl_crash) {
            game_state = 2;
            crashed++;
            lives--;
            draw_objects();
            erase_bg(BUGGY_X - 1, buggy_y - 3, BUGGY_W + 4,
                     BUGGY_H + 3);
            explosion(BUGGY_X, buggy_y);
            sfx_start(2);
            draw_hud();
            for (pl_i = 0; pl_i < 46; pl_i++) {
                pl_dt = frame_wait();
                frame_no++;
                sfx_tick(pl_dt, 0);
                (void)read_input();
            }
            sound_off();
            if (lives > 0) {
                game_state = 1;
                reset_run(0);
                set_msg("PREPARE-SE!");
                hud_last_msg = -1;
            }
            continue;
        }
        draw_objects();
        draw_hud();
        sfx_tick(pl_dt, 1);
    }
    game_state = 3;
}

/* ---------------- telas ---------------- */
static int scr_input, scr_prev, scr_i;
static int scr_ufo_x;

static void title_screen(void)
{
    scr_prev = 0xFFFF;
    game_state = 0;
    init_background();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_scene();
    /* veiculo, cratera e disco de enfeite */
    draw_crater(84, 30);
    draw_rock(62, 11);
    buggy_y = GROUND_Y - BUGGY_H;
    draw_buggy(24, buggy_y);
    scr_ufo_x = 88;
#ifdef GR_MODE
    ufo_y = 34;
#else
    ufo_y = UFO_Y;
#endif
    draw_ufo(scr_ufo_x, ufo_y);
#ifdef GR_MODE
    rect_fast(0, 0, 128, 24, COL_BLUE);
    draw_text_c(1, "MOON", COL_YELLOW, 2);
    draw_text_c(12, "PATROL", COL_RED, 2);
    rect_fast(0, 23, 128, 1, COL_GREEN);
    rect_fast(0, 25, 128, 7, COL_BLUE);
    draw_text_c(26, "Q PULA M ATIRA O P VELOCIDADE", COL_GREEN, 1);
    rect_fast(0, 57, 128, 7, COL_BLUE);
    draw_text_c(58, "M TECLADO - FOGO JOYSTICK", COL_YELLOW, 1);
#else
    rect_fast(0, 0, 128, 48, COL_BLUE);
    draw_text_c(3, "MOON", COL_YELLOW, 3);
    draw_text_c(21, "PATROL", COL_RED, 3);
    rect_fast(0, 40, 128, 1, COL_GREEN);
    draw_text_c(44, "PULE CRATERAS ATIRE NAS ROCHAS",
                COL_YELLOW, 1);
    rect_fast(0, 176, 128, 16, COL_BLUE);
    draw_text_c(178, "M TECLADO - FOGO JOYSTICK", COL_YELLOW, 1);
    draw_text_c(185, "Q PULA M ATIRA O P VELOCIDADE",
                COL_GREEN, 1);
#endif
    for (;;) {
        scr_input = read_input();
        if ((scr_input & IN_FIRE) && !(scr_prev & IN_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            sound_off();
            return;
        }
        scr_prev = scr_input;
        if ((frame_no & 1) == 0) {      /* disco cruzando */
            erase_bg(scr_ufo_x - 1, ufo_y - 1, 18, UFO_H + 2);
            scr_ufo_x--;
            if (scr_ufo_x < -18)
                scr_ufo_x = 130;
            draw_ufo(scr_ufo_x, ufo_y);
        }
        if ((frame_no & 7) == 0) {      /* rodas girando */
            erase_bg(23, buggy_y - 3, BUGGY_W + 4, BUGGY_H + 3);
            draw_buggy(24, buggy_y);
        }
        frame_wait();
        frame_no++;
    }
}

static void game_over_screen(void)
{
    scr_prev = 0xFFFF;
#ifdef GR_MODE
    rect_fast(14, 10, 100, 46, COL_GREEN);
    rect_fast(16, 12, 96, 42, COL_BLUE);
    draw_text_c(15, "FIM DE JOGO", COL_YELLOW, 1);
    draw_text(30, 24, "PONTOS", COL_GREEN, 1);
    draw_num(58, 24, score, 5, COL_YELLOW);
    draw_text(30, 31, "RECORDE", COL_GREEN, 1);
    draw_num(58, 31, hi_score, 5, COL_YELLOW);
    draw_text(30, 38, "SETOR", COL_GREEN, 1);
    hud_buf[0] = (char)('A' + (sector - 1) % 26);
    hud_buf[1] = 0;
    draw_text(58, 38, hud_buf, COL_YELLOW, 1);
    draw_text_c(47, "FOGO VOLTA", COL_GREEN, 1);
#else
    rect_fast(14, 58, 100, 76, COL_GREEN);
    rect_fast(16, 60, 96, 72, COL_BLUE);
    draw_text_c(68, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(30, 94, "PONTOS", COL_GREEN, 1);
    draw_num(58, 94, score, 5, COL_YELLOW);
    draw_text(30, 104, "RECORDE", COL_GREEN, 1);
    draw_num(58, 104, hi_score, 5, COL_YELLOW);
    draw_text(30, 114, "SETOR", COL_GREEN, 1);
    hud_buf[0] = (char)('A' + (sector - 1) % 26);
    hud_buf[1] = 0;
    draw_text(58, 114, hud_buf, COL_YELLOW, 1);
    draw_text_c(124, "FOGO VOLTA", COL_GREEN, 1);
#endif
    for (;;) {
        scr_input = read_input();
        if ((scr_input & IN_FIRE) && !(scr_prev & IN_FIRE))
            return;
        scr_prev = scr_input;
        frame_wait();
        frame_no++;
    }
}

/* ---------------- modo de jogo e partida ---------------- */
#define MC_PLAY    ((volatile unsigned char *)0x0104)
#define MC_PLAYMX  ((volatile unsigned char *)0x0105)
#define MC_HEAD    ((volatile unsigned char *)0x0106)
#define MC_RCRDPT  ((volatile unsigned int *)0x0109)
#define MC_RECORD  ((volatile unsigned char *)0x010B)
#define MC_KEY0    ((volatile unsigned char *)0x011B)
#define MC_JOB     ((volatile unsigned char *)0x0120)
#define MC_SHAPE0  ((volatile unsigned char *)0x0125)
#define MC_JOBM    ((volatile unsigned char *)0x0130)
#define MC_DSNAM   ((volatile unsigned int *)0x0163)
#define MC_DENAM   ((volatile unsigned int *)0x0165)

static int gm_i;
static volatile unsigned char *gm_page;

static void gaming_mode_init(void)
{
    gm_page = (volatile unsigned char *)0x0100;
    for (gm_i = 0; gm_i < 256; gm_i++)
        gm_page[gm_i] = 0xFF;       /* musica/shape/etc. desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (gm_i = 0; gm_i < 16; gm_i++)
        MC_RECORD[gm_i] = 0;
    for (gm_i = 0; gm_i < 4; gm_i++)
        MC_KEY0[gm_i] = 0xFF;
    *MC_JOB = 0xC9;                 /* RET */
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
    *MC_JOBM = 0xC9;                /* RET */
    gm_page[0x39] = 0;
    gm_page[0x42] = 0;
    gm_page[0x4B] = 0;
    gm_page[0x5E] = 0;
    *MC_DSNAM = 0x8000;
    *MC_DENAM = 0x8200;
}

int main(void)
{
    hi_score = 0;
    rng_state = 0xACE1U;
    scroll_dx = 2;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, VIDEO_VAL);      /* MC6847 CG6/GR, CSS=0 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        rng_state ^= (unsigned int)ticks | 1U;
        play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
