#!/usr/bin/env python3
"""Smoke test do binario do Moon Patrol num emulador Z80
generico (sem BIOS): carrega em 0x0100, entra em 0x0200
(modo gaming/TLOAD do z88dk), simula AY-3-8910 e porta 0x80,
dispara a IRQ de 368 Hz e confere a VRAM CG6 128x192 ou
GR 128x64. Variaveis lidas pelos enderecos do .map (-m).

A simulacao do AY impoe a direcao do reg7, comecando com
reg7=0xFF (errada de proposito): o latch de linha (reg14) so
vale com IOA saida e a matriz (reg15) so le com IOB entrada.

Matriz (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): rola e pontua por
     distancia, P acelera, O freia, Q pula e pousa, tiro
     destroi rocha plantada, tiro para cima destroi disco
     plantado, setor avanca ao completar a distancia.
  2. cratera plantada sob o veiculo rolando: batida.
  3. pulo plantado sobre a cratera: nao bate, conta +30.
  4. fogo do joystick comeca (modo joystick): direita
     acelera, cima pula, fogo atira.
  5. ultima vida perdida: fim de jogo e volta ao titulo.
Previews: preview-<modo>.png e preview-title-<modo>.png.
Uso: smoke_z80.py [moon|moon-gr]  (modo inferido do nome)
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "moon"
GR = "-gr" in BIN or (len(sys.argv) > 2 and sys.argv[2] == "gr")
SCREEN_H = 64 if GR else 192
VIDEO_VAL = 0x88 if GR else 0x98
MODE = "gr" if GR else "cg6"
GROUND_Y = 50 if GR else 166
BUGGY_H = 8 if GR else 13
UFO_Y = 24 if GR else 76
GROUND_TOP = GROUND_Y - BUGGY_H     # buggy_y no solo

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_buggy_y", "_buggy_y16", "_vel_y", "_on_ground",
             "_speed_level", "_scroll_dx", "_score", "_lives",
             "_sector", "_sector_dist", "_crashed",
             "_craters_jumped", "_rocks_shot", "_ufos_shot",
             "_shots_fired", "_spawn_in", "_ufo_in",
             "_ufo_active", "_ufo_x", "_ufo_y", "_ufo_base_y",
             "_bomb_active", "_bomb_cool", "_obs_type", "_obs_x", "_obs_w",
             "_invuln_frames", "_game_state",
             "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038,
                                bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x3FFF
        self.ay_reg = 0
        self.ay_regs = [0] * 16
        self.ay_regs[7] = 0xFF      # direcao errada de proposito
        self.keylatch = 0xFF
        self.video_mode = None
        self.pressed = {line: 0 for line in range(8)}
        self.reg7_writes = 0
        self.latches_seen = set()
        self.direction_violations = 0
        self.m.set_output_callback(self.on_output)
        self.m.set_input_callback(self.on_input)

    def on_output(self, port, value):
        port &= 0xFF
        if port == 0x80:
            self.video_mode = value
        elif port == 0x20:
            self.ay_reg = value & 0x0F
        elif port == 0x60:
            reg = self.ay_reg
            if reg == 7:
                self.reg7_writes += 1
            if reg == 14:
                if self.ay_regs[7] & 0x40:
                    self.keylatch = value
                    self.latches_seen.add(value)
                else:
                    self.direction_violations += 1
            self.ay_regs[reg] = value

    def on_input(self, port):
        port &= 0xFF
        if port == 0x40:
            if self.ay_reg == 15:
                if self.ay_regs[7] & 0x80:
                    self.direction_violations += 1
                    return self.ay_regs[15]
                data = 0xFF
                for line, mask in self.pressed.items():
                    if not (self.keylatch >> line) & 1:
                        data &= ~mask
                return data & 0xFF
            return self.ay_regs[self.ay_reg]
        return 0xFF

    def run(self, sec):
        for _ in range(int(sec * 368)):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()

    def press(self, line, mask, sec=0.3):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.3)

    def hold(self, line, mask, sec):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value, idx=0):
        addr = symbols[name] + idx * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def colors(self):
        counts = [0, 0, 0, 0]
        for i in range(0x8000, 0x8000 + SCREEN_H * 32):
            b = self.m.memory[i]
            for shift in (6, 4, 2, 0):
                counts[(b >> shift) & 3] += 1
        return counts

    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


def save_png_best(sim, png, sec=0.4):
    # captura o quadro com mais vermelho (objetos desenhados,
    # nao o meio do apagar/redesenhar)
    best = None
    best_red = -1
    for _ in range(int(sec / 0.003)):
        sim.run(0.003)
        red = sim.colors()[3]
        if red > best_red:
            best_red = red
            best = bytes(sim.m.memory[0x8000:
                                      0x8000 + SCREEN_H * 32])
    sim.m.memory[0x8000:0x8000 + SCREEN_H * 32] = best
    save_png(sim, png)


def save_png(sim, png):
    palette = [(0, 200, 0), (240, 220, 0), (0, 60, 220),
               (220, 30, 30)]
    from PIL import Image
    img = Image.new("RGB", (128, SCREEN_H))
    img.putdata([palette[sim.pixel(x, y)]
                 for y in range(SCREEN_H) for x in range(128)])
    # 512x768 nos dois modos: no GR os pixels ficam altos,
    # como na tela de verdade (64 linhas esticadas)
    img = img.resize((512, 768), Image.NEAREST)
    img.save(png)


checks = []


def check(name, ok, detail=""):
    checks.append(ok)
    print(("OK  " if ok else "FALHA"), name, detail)


def clear_world(sim):
    """sem obstaculos/disco/bomba e sem spawn por um tempo"""
    for i in range(6):
        sim.poke("_obs_type", 0, i)
    sim.poke("_ufo_active", 0)
    sim.poke("_bomb_active", 0)
    sim.poke("_bomb_cool", 9000)
    sim.poke("_spawn_in", 9000)
    sim.poke("_ufo_in", 9000)


def plant_obs(sim, idx, typ, x, w):
    sim.poke("_obs_type", typ, idx)
    sim.poke("_obs_x", x, idx)
    sim.poke("_obs_w", w, idx)


# ---------- cenario 1: titulo, M comeca, controles e tiros
sim = Sim()
sim.run(1.2)
check("video %s (porta 0x80=0x%02x)" % (MODE.upper(), VIDEO_VAL),
      sim.video_mode == VIDEO_VAL,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y4/Y5/Y7",
      {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80
      and mem[0x165] == 0x00 and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (ceu azul + solo verde + vermelho)",
      sim.colors()[2] > SCREEN_H * 32 and sim.colors()[0] > SCREEN_H * 4
      and sim.colors()[3] > 50, str(sim.colors()))
check("estado titulo", sim.var("_game_state") == 0,
      str(sim.var("_game_state")))
save_png_best(sim, "preview-title-%s.png" % MODE)
print("preview-title-%s.png atualizado" % MODE)

sim.press(5, 0x02)                  # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado, rolando no solo",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_lives") == 3 and sim.var("_sector") == 1
      and sim.var("_on_ground") == 1
      and sim.var("_buggy_y") == GROUND_TOP,
      "vidas=%d setor=%d y=%d" % (sim.var("_lives"),
      sim.var("_sector"), sim.var("_buggy_y")))
clear_world(sim)
d0 = sim.var("_sector_dist")
s0 = sim.var("_score")
sim.run(1.0)
check("rola sozinho: distancia e pontos sobem",
      sim.var("_sector_dist") > d0 + 30 and sim.var("_score") > s0,
      "dist %d -> %d pontos %d -> %d" % (d0,
      sim.var("_sector_dist"), s0, sim.var("_score")))
sim.hold(0, 0x04, 0.4)              # P acelera
check("P acelera (velocidade 2, dx 3)",
      sim.var("_speed_level") == 2 and sim.var("_scroll_dx") == 3,
      "nivel=%d dx=%d" % (sim.var("_speed_level"),
      sim.var("_scroll_dx")))
sim.hold(7, 0x02, 0.4)              # O freia
check("O freia (velocidade 0, dx 1)",
      sim.var("_speed_level") == 0 and sim.var("_scroll_dx") == 1,
      "nivel=%d dx=%d" % (sim.var("_speed_level"),
      sim.var("_scroll_dx")))
sim.run(0.2)
check("soltou: volta a velocidade media",
      sim.var("_speed_level") == 1, str(sim.var("_speed_level")))
clear_world(sim)
sim.hold(1, 0x04, 0.3)              # Q pula
check("Q pula (sai do solo)",
      sim.var("_on_ground") == 0
      and sim.var("_buggy_y") < GROUND_TOP - 5,
      "y=%d solo=%d" % (sim.var("_buggy_y"), GROUND_TOP))
sim.run(1.2)
check("pousa de volta no solo",
      sim.var("_on_ground") == 1
      and sim.var("_buggy_y") == GROUND_TOP
      and sim.var("_crashed") == 0,
      "y=%d batidas=%d" % (sim.var("_buggy_y"),
      sim.var("_crashed")))
# tiro destroi rocha plantada a frente
clear_world(sim)
plant_obs(sim, 0, 2, 66, 11)        # rocha
s0 = sim.var("_score")
sim.hold(5, 0x02, 0.5)              # M atira
sim.run(0.4)
check("tiro para a frente destroi a rocha (+50)",
      sim.var("_rocks_shot") >= 1 and sim.var("_score") >= s0 + 50
      and sim.var("_shots_fired") >= 1,
      "rochas=%d pontos %d -> %d tiros=%d" % (
      sim.var("_rocks_shot"), s0, sim.var("_score"),
      sim.var("_shots_fired")))
# tiro para cima destroi disco plantado
clear_world(sim)
sim.poke("_ufo_active", 1)
sim.poke("_ufo_x", 38 if GR else 44)
sim.poke("_ufo_base_y", UFO_Y)
sim.poke("_ufo_y", UFO_Y)
s0 = sim.var("_score")
sim.hold(5, 0x02, 0.8)              # M atira (frente + cima)
sim.run(0.6)
check("tiro para cima destroi o disco (+100)",
      sim.var("_ufos_shot") >= 1 and sim.var("_score") >= s0 + 100,
      "discos=%d pontos %d -> %d" % (sim.var("_ufos_shot"), s0,
      sim.var("_score")))
# setor avanca ao completar a distancia
clear_world(sim)
sim.poke("_sector_dist", 1580)
s0 = sim.var("_score")
sim.run(0.8)
check("completar a distancia avanca o setor com bonus",
      sim.var("_sector") >= 2 and sim.var("_score") > s0,
      "setor=%d pontos %d -> %d" % (sim.var("_sector"), s0,
      sim.var("_score")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
check("nao travou (halted=False)", not sim.m.halted)
# cena do preview: pulando a cratera, rocha e disco a frente
clear_world(sim)
plant_obs(sim, 0, 1, 46, 30)        # cratera
plant_obs(sim, 1, 2, 96, 11)        # rocha
sim.poke("_ufo_active", 1)
sim.poke("_ufo_x", 78)
sim.poke("_ufo_base_y", UFO_Y)
sim.poke("_ufo_y", UFO_Y)
sim.poke("_on_ground", 0)
sim.poke("_buggy_y16", (GROUND_TOP - (16 if GR else 26)) << 4)
sim.poke("_vel_y", -40)
save_png_best(sim, "preview-%s.png" % MODE, sec=0.25)
print("preview-%s.png atualizado" % MODE)

# ---------- cenario 2: cratera sob o veiculo rolando bate
sim2 = Sim()
sim2.run(1.2)
sim2.press(5, 0x02)
sim2.run(0.4)
clear_world(sim2)
plant_obs(sim2, 0, 1, 16, 30)       # cratera sob as rodas
sim2.run(3.0)
check("entrar rolando na cratera bate e perde veiculo",
      sim2.var("_crashed") >= 1 and sim2.var("_lives") == 2,
      "batidas=%d vidas=%d" % (sim2.var("_crashed"),
                               sim2.var("_lives")))

# ---------- cenario 3: pulo sobre a cratera conta e nao bate
sim3 = Sim()
sim3.run(1.2)
sim3.press(5, 0x02)
sim3.run(0.4)
clear_world(sim3)
plant_obs(sim3, 0, 1, 14, 28)       # cratera sob o veiculo...
sim3.poke("_on_ground", 0)          # ...mas ele esta no ar
sim3.poke("_buggy_y16", (GROUND_TOP - (14 if GR else 24)) << 4)
sim3.poke("_vel_y", -60)
s0 = sim3.var("_score")
sim3.hold(0, 0x04, 1.6)             # P: rapido, atravessa no ar
sim3.run(0.6)
check("pular a cratera conta (+30) sem bater",
      sim3.var("_craters_jumped") >= 1
      and sim3.var("_crashed") == 0 and sim3.var("_lives") == 3
      and sim3.var("_score") >= s0 + 30,
      "crateras=%d batidas=%d pontos %d -> %d" % (
      sim3.var("_craters_jumped"), sim3.var("_crashed"), s0,
      sim3.var("_score")))

# ---------- cenario 4: joystick
sim4 = Sim()
sim4.run(1.2)
sim4.press(1, 0x20)                 # fogo / tecla 9
sim4.run(0.4)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_game_state") == 1
      and sim4.var("_lives") == 3)
clear_world(sim4)
sim4.hold(1, 0x10, 0.4)             # joystick direita
check("joystick direita acelera",
      sim4.var("_speed_level") == 2, str(sim4.var("_speed_level")))
sim4.run(0.2)
sim4.hold(1, 0x02, 0.3)             # joystick cima pula
check("joystick cima pula",
      sim4.var("_on_ground") == 0
      and sim4.var("_buggy_y") < GROUND_TOP - 5,
      "y=%d" % sim4.var("_buggy_y"))
sim4.run(1.2)
clear_world(sim4)
t0 = sim4.var("_shots_fired")
sim4.hold(1, 0x20, 0.5)             # fogo atira
check("fogo do joystick atira",
      sim4.var("_shots_fired") > t0,
      "tiros %d -> %d" % (t0, sim4.var("_shots_fired")))
check("nao travou no joystick (halted=False)", not sim4.m.halted)

# ---------- cenario 5: fim de jogo volta ao titulo
sim5 = Sim()
sim5.run(1.2)
sim5.press(5, 0x02)
sim5.run(0.4)
clear_world(sim5)
sim5.poke("_lives", 1)
plant_obs(sim5, 0, 1, 16, 30)
sim5.run(3.2)
check("perder o ultimo veiculo e fim de jogo",
      sim5.var("_lives") == 0 and sim5.var("_game_state") == 3,
      "vidas=%d estado=%d" % (sim5.var("_lives"),
                              sim5.var("_game_state")))
sim5.press(5, 0x02)                 # M volta
sim5.run(0.4)
check("fogo no fim de jogo volta ao titulo",
      sim5.var("_game_state") == 0, str(sim5.var("_game_state")))

ok = all(checks)
print("SMOKE TEST (%s):" % MODE.upper(), "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
