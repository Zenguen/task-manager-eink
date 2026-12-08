#!/usr/bin/env python3
"""Controle pelo PC: substitui o teclado e a roda enquanto eles não chegam.

Lê as teclas sem precisar de Enter e manda para a placa pelo USB:
  Setas cima/baixo     girar a roda (item anterior / próximo)
  Setas esquerda/dir.  página anterior / próxima
  Enter                linha vazia = selecionar (marca a tarefa); com texto = executa o comando
  Esc                  apaga a linha digitada
  Backspace            apaga um caractere
  Ctrl+C               sai

Uso:  pip install pyserial
      python tools/controle_pc.py            (acha a placa sozinho)
      python tools/controle_pc.py --porta COM5
      python tools/controle_pc.py --log saida.txt   (também grava tudo o que a placa manda,
                                                     ex.: tempos [EPD] e bateria [BAT])

Feche o "pio device monitor" antes: só um programa pode abrir a porta.
Spec: docs/specs/00-fundacao.md
"""
import argparse
import sys
import threading

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("Falta o pyserial. Instale com:  pip install pyserial")

ESPRESSIF_VID = 0x303A  # ESP32-S3 com USB nativo

UP, DOWN, RIGHT, LEFT = b"\x1b[A", b"\x1b[B", b"\x1b[C", b"\x1b[D"
ESC, ENTER, BACKSPACE = b"\x1b", b"\n", b"\x7f"


def achar_porta():
    portas = list(list_ports.comports())
    for p in portas:
        if p.vid == ESPRESSIF_VID:
            return p.device
    nomes = ", ".join(p.device for p in portas) or "nenhuma"
    sys.exit(f"Placa não encontrada (VID 303A). Portas disponíveis: {nomes}. Use --porta.")


# ---------- leitura de teclas, uma por vez ----------
if sys.platform == "win32":
    import msvcrt

    SETAS_WIN = {"H": UP, "P": DOWN, "M": RIGHT, "K": LEFT}

    class Teclado:
        def __enter__(self):
            return self

        def __exit__(self, *args):
            pass

        def ler(self):
            """Retorna (bytes para a placa, texto para mostrar) ou None para ignorar."""
            c = msvcrt.getwch()
            if c in ("\x00", "\xe0"):  # tecla especial: vem um segundo código
                return SETAS_WIN.get(msvcrt.getwch())
            return c
else:
    import termios
    import tty

    class Teclado:
        def __enter__(self):
            self.fd = sys.stdin.fileno()
            self.antigo = termios.tcgetattr(self.fd)
            tty.setcbreak(self.fd)
            return self

        def __exit__(self, *args):
            termios.tcsetattr(self.fd, termios.TCSADRAIN, self.antigo)

        def ler(self):
            c = sys.stdin.read(1)
            if c != "\x1b":
                return c
            # Sequência de seta (ESC [ X). Um Esc sozinho não tem continuação.
            import select
            if not select.select([sys.stdin], [], [], 0.05)[0]:
                return ESC
            seq = c + sys.stdin.read(1)
            if seq == "\x1b[":
                seq += sys.stdin.read(1)
            return {"\x1b[A": UP, "\x1b[B": DOWN, "\x1b[C": RIGHT, "\x1b[D": LEFT}.get(seq)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--porta", help="porta serial (ex.: COM5 ou /dev/ttyACM0)")
    ap.add_argument("--log", help="arquivo onde gravar tudo o que a placa manda (acrescenta no fim)")
    args = ap.parse_args()

    porta = args.porta or achar_porta()
    try:
        placa = serial.Serial(porta, 115200, timeout=0.1)
    except serial.SerialException as e:
        sys.exit(f"Não consegui abrir {porta}: {e}\nO pio device monitor está aberto?")

    registro = open(args.log, "a", encoding="utf-8") if args.log else None
    if registro:
        print(f"Gravando a saída da placa em {args.log}")
    print(f"Conectado em {porta}. Setas navegam, Enter seleciona, Esc apaga a linha, Ctrl+C sai.\n")
    linha = []  # o que está sendo digitado (a placa ainda não mostra isso na tela)
    trava = threading.Lock()
    rodando = True

    def mostrar_linha():
        sys.stdout.write("\r\x1b[K> " + "".join(linha))
        sys.stdout.flush()

    def ouvir_placa():
        while rodando:
            try:
                dados = placa.read(256)
            except serial.SerialException:
                print("\n[PC] A placa desconectou.")
                return
            if dados:
                if registro:
                    registro.write(dados.decode("utf-8", "replace"))
                    registro.flush()
                with trava:
                    sys.stdout.write("\r\x1b[K" + dados.decode("utf-8", "replace").replace("\n", "\r\n"))
                    mostrar_linha()

    threading.Thread(target=ouvir_placa, daemon=True).start()

    try:
        with Teclado() as teclado:
            mostrar_linha()
            while True:
                tecla = teclado.ler()
                if tecla is None:
                    continue
                if tecla == "\x03":  # Ctrl+C no Windows chega como caractere
                    break
                with trava:
                    if isinstance(tecla, bytes):  # seta ou Esc
                        placa.write(tecla)
                        if tecla == ESC:
                            linha.clear()
                    elif tecla in ("\r", "\n"):
                        placa.write(ENTER)
                        sys.stdout.write("\r\n")
                        linha.clear()
                    elif tecla in ("\x08", "\x7f"):
                        placa.write(BACKSPACE)
                        if linha:
                            linha.pop()
                    elif tecla.isprintable():
                        placa.write(tecla.encode("utf-8"))
                        linha.append(tecla)
                    mostrar_linha()
    except KeyboardInterrupt:
        pass
    finally:
        rodando = False
        placa.close()
        if registro:
            registro.close()
        print("\nAté mais.")


if __name__ == "__main__":
    main()
