# On Arch and Omarchy Linux:
#    sudo pacman -S --needed gcc make base-devel pkgconf ncurses libvterm espeak-ng xclip wl-clipboard

all:
	gcc -O2 -Wall -Wextra -pedantic -std=c11 \
	$(shell pkg-config --cflags vterm ncursesw) \
	pina_shell_3.c -o pina_shell_3.exe \
	$(shell pkg-config --libs vterm ncursesw) \
	-lpthread -lutil

clean:
	rm -f ./pina_shell_3.exe

run:
	./pina_shell_3.exe
