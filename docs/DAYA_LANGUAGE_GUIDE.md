# Daya Language Guide

Daya is a compact, imperative programming language for `.dya` files. It focuses on readable commands, built-in operating-system and server features, reusable packages, and rapid creation of terminal, desktop, web, and game applications.

This guide describes the syntax demonstrated by the repository. For the server-specific C library and HTTP routes, see [SERVER_DOCUMENTATION.md](SERVER_DOCUMENTATION.md).

## Running a Program

The repository includes a Daya executable:

```powershell
.\daya.exe package/pak/hello/main.dya
```

On a system where `daya` is available on `PATH`, the same pattern can be written as:

```bash
daya package/pak/hello/main.dya
```

Use forward slashes or platform-native path separators in file paths. A program starts at the first statement and runs until its end.

## Variables and Values

Variables are assigned with `=`. Daya names may contain letters, digits, and underscores, but should not start with a digit.

```dya
nama = "Daya"
versi = 2
aktif = true
harga = 15000
jumlah = 3
total = harga * jumlah
```

Daya supports text strings, integers, and boolean literals. `true` is `1`, and `false` is `0`.

Strings can be combined with the `+` operator:

```dya
pesan = "Halo " + nama
pin pesan
pin "Versi " + versi
```

## Output

Use `pin` or `print` to write a value to the terminal:

```dya
pin "Halo Daya!"
pin 2 + 3 * 4
```

`print` is an alias for `pin`.

## Input

Use `input` to read a value from the user:

```dya
nama = input "Masukkan nama: "
angka = input "Masukkan angka: "

pin "Halo, " + nama
pin "Dua kali angka: " + (angka * 2)
```

An optional prompt is accepted by `input "Prompt"`. Numeric input can be used directly in arithmetic expressions.

## Operators

The common arithmetic and comparison operators are:

| Operator | Use |
| --- | --- |
| `+` | Addition or string concatenation |
| `-` | Subtraction |
| `*` | Multiplication |
| `/` | Division |
| `==` | Equal |
| `!=` | Not equal |
| `<`, `<=` | Less than |
| `>`, `>=` | Greater than |

Parentheses control expression precedence:

```dya
pin 2 + 3 * 4
pin (2 + 3) * 4
```

For complex conditions, Daya also provides the words `and`, `or`, and `not` in expressions.

## Comments

Start a comment with `;`. Everything after `;` on that line is ignored:

```dya
; This is a comment
nama = "Daya"  ; This comment starts after the statement
```

## Conditionals

Use `if`, optional `elif` branches, optional `else`, and `end`:

```dya
nilai = 75

if nilai >= 90
    pin "A"
elif nilai >= 75
    pin "B"
else
    pin "Perlu belajar lagi"
end
```

The trailing colon is optional:

```dya
if nilai >= 75:
    pin "Lulus"
end
```

## Loops

Use `while` and `end` for repeated execution:

```dya
i = 0
while i < 5
    i = i + 1
    pin i
end
```

Use `break` to exit a loop and `cont` to skip to the next iteration:

```dya
i = 0
while i < 8
    i = i + 1
    if i == 2
        cont
    end
    if i == 6
        break
    end
    pin i
end
```

## Functions

Define a reusable function with `mod` or `def`. Return a value with `ret` or `return`:

```dya
mod faktorial(n):
    if n <= 1:
        ret 1
    end
    ret n * faktorial(n - 1)
end

hasil = faktorial(5)
pin "Faktorial 5 = " + hasil
```

Functions may be recursive. `def` is an alias for `mod`, and `return` is an alias for `ret`.

## Packages and Imports

Reusable modules live under `package/pack/`. Import a package by name and call its functions:

```dya
import helper

sapa("Daya Developer")
luas = hitung_luas(12, 5)
print "Luas persegi panjang: " + luas
```

The package installer also accepts a package URL:

```powershell
.\daya.exe install https://github.com/user/repository
```

The installed package is then available through `import`.

To author a package, place reusable `mod` or `def` functions in `main.dya` and use `package/pack/TEMPLATE/` as a starting point.

## Common Standard Packages

The repository includes packages for many application areas:

| Area | Packages |
| --- | --- |
| Data | `jsonlib`, `csvlib`, `dblib`, `validator` |
| Files and system | `fslib`, `oslib`, `env`, `sysinfo`, `datetime` |
| Text and math | `strlib`, `mathlib`, `math_adv`, `stats`, `finance` |
| Web and networking | `router`, `middleware`, `netlib`, `auth`, `crypto` |
| Interfaces | `gui_simple`, `gui_tk`, `gui_qt`, `gui_kivy`, `gui_toga`, `gui_modern`, `tui_modern` |
| Games and media | `game_engine`, `gamelib`, `anim`, `plot`, `media`, `tts` |
| AI | `llama` |

See `package/pack/` for package implementations and `package/pak/` for runnable examples.

## Web and Server Applications

A Daya server can register routes, serve files, expose SQLite queries, proxy other applications, and run background processes:

```dya
srv_text "/api/hello" "Halo dari Daya"
srv_dir "/" "public"
db_open "sql/localdata.sqlite"
srv_listen 18081
```

See [SERVER_DOCUMENTATION.md](SERVER_DOCUMENTATION.md) for the server API and build instructions.

## Desktop and Terminal Applications

Daya also includes commands for native windows, terminal interfaces, and WebView applications. Examples are available under `package/pak/`:

```text
package/pak/tui_app/
package/pak/gui_app/
package/pak/webview_app/
package/pak/game_tui/
package/pak/game_gui/
```

## Build a Standalone Executable

On Windows, compile a `.dya` program into an executable:

```powershell
.\daya.exe build main.dya main.exe
.\main.exe
```

For a desktop GUI build:

```powershell
.\daya.exe build package/pak/gui_app/main.dya gui_app.exe gui
```

For a terminal build:

```powershell
.\daya.exe build package/pak/tui_app/main.dya tui_app.exe terminal
```

The exact executable and build modes available depend on the included Daya runtime.
