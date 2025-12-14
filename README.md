# Pina_Shell_3 - A Shell for Linux in C that speaks
A Shell for Linux that speaks using the espeak-ng tts - Text To Speach.

## Description
A simple but possibly very useful shell for Linux, see also the pe - Pina Editor for a tts editor. This editor is made in the C programming language. <br>
This shell, maybe can be used by Visually Impaired persons. Currenctly its in a very experimental stage <br>
The speach speed rate can be channged in a global variable at the beginning of the code, from very slow to very fast.

## Screenshot

![./images/pina_shell_3_with_tts.png](./images/pina_shell_3_with_tts.png)

## Key Bindings

```
Keybindings ( chosen to avoid tmux prefix conflicts )

These are all function keys ( tmux rarely binds them without prefix ):

F1  : Help ( also speaks the bindings )
F2  : Cycle echo mode: OFF -> CHAR -> WORD
F3  : STOP speech immediately ( kills current espeak + clears queue )
F4  : Toggle “speak new output lines” ( OFF by default )
F5  : Speak current line ( NORMAL + REVIEW )
F6  : Toggle REVIEW mode ( scrollback navigator )
F7  : Start/clear selection ( in REVIEW mode )
F8  : Copy selection to system clipboard ( REVIEW mode )
F9  : Paste from system clipboard into shell ( NORMAL mode )
F10 : HISTORY browser ( read ~/.bash_history, speak & insert )

In REVIEW mode extra keys:
   / : Search ( type query, Enter = find next, Esc = cancel )
   n : Search next
   N : Search previous
   S : Toggle search scope ( command output / whole buffer )
   [ : Jump to previous command output start ( speaks command )
   ] : Jump to next command output start ( speaks command )
   a : Select ALL review buffer
   A : Select current command output block

In HISTORY mode extra keys:
   /     : Filter by substring
   ESC   : To remove the filter
   Enter : To select 

Arrows    : move cursor and speak line ( or char, if echo=CHAR )
PgUp/PgDn : page scroll
Home/End  : start/end of line
Ctrl-Home / Ctrl-End : top/bottom of buffer
Enter     : speak current line again

```

## Packages that need to be installed, it may depend on you Linux distribution

```
To compile this shell you need to to install the following packages:

ARCH or Omarchy:

  sudo pacman -S --needed base-devel pkgconf ncurses libvterm

  sudo pacman -S --needed espeak-ng   # or: espeak
  sudo pacman -S --needed wl-clipboard  # Wayland clipboard helpers (wl-copy/wl-paste)

  # or if you’re on X11:

  sudo pacman -S --needed xclip


(Not tested)
Ubuntu:

  sudo apt update
  sudo apt install -y build-essential pkg-config libncurses-dev libvterm-dev

  sudo apt install -y espeak-ng   # or: espeak
  sudo apt install -y wl-clipboard

  # or if you’re on X11:

  sudo apt install -y xclip

(Not tested)
Raspberry Pi:

  sudo apt update
  sudo apt install -y build-essential pkg-config libncurses-dev libvterm-dev
  sudo apt install -y espeak-ng wl-clipboard   # (or espeak / xclip depending on your setup)

```

## How to Compile

``` bash

make clean
make
./pina_shell_3.exe

```

## License
MIT Open Source License

## Have fun
Best regards, <br>
Joao Carvalho
