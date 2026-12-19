# ⚡ Daya Programming Language & Portable Server

**Daya** adalah bahasa pemrograman modern yang serbaguna, dirancang untuk kemudahan pengembangan mulai dari aplikasi CLI, TUI, GUI lintas platform, *game development*, hingga *web server* dan integrasi AI. Dengan ekstensi file `.dya`, Daya hadir dengan ekosistem *standard library* (`pack/`) dan contoh proyek siap pakai (`pak/`) yang sangat lengkap.

---

## ✨ Fitur Utama

* **🌐 Web Server & Networking Built-in:** Dilengkapi pustaka untuk membangun server HTTP/Web dengan cepat (`server`, `serve`, `router`, `middleware`, `netlib`).
* **🖥️ Multi-Backend GUI & TUI:** Mendukung berbagai *framework* antarmuka grafis (Qt, Kivy, Toga, Tkinter, hingga *Modern GUI* & *Webview*) serta antarmuka terminal modern (`tui_modern`).
* **🎮 Pengembangan Game & Animasi:** Tersedia modul `game_engine`, `gamelib`, dan `anim` untuk membuat aplikasi interaktif dan game (baik berbasis GUI maupun TUI).
* **🤖 Integrasi AI & Media:** Dukungan bawaan untuk integrasi model bahasa (`llama`), *Text-to-Speech* (`tts`), dan pemrosesan media (`media`).
* **🔐 Keamanan & Utilitas Lengkap:** Mencakup modul kriptografi (`crypto`), autentikasi (`auth`), manajemen database (`dblib`), manipulasi data (`jsonlib`, `csvlib`), serta statistik dan finansial.

---

## 📥 1. Persiapan & Instalasi Portable Server

### A. Mengunduh Repositori
Clone repositori **Daya Language Portable Server** ke komputer lokal Anda:

```bash
git clone https://github.com/extension-publisher-vsx-registry/daya-language-portable-server.git
cd daya-language-portable-server
```

### B. Memeriksa Entrypoint & Runtime
Karena repositori ini bersifat *portable*, periksa file manifest atau skrip utama di dalam direktori hasil clone sebelum menjalankan:
* **File manifest:** `README.md`, `package.json`, `pyproject.toml`, atau `Cargo.toml` (untuk mengetahui runtime yang dibutuhkan).
* **Direktori executable/skrip:** cek folder `bin/`, `scripts/`, atau file *entry* utama server.
* **Struktur paket Daya:** pastikan direktori `package/pack/` (pustaka) dan `package/pak/` (contoh proyek) berada di dalam *workspace* yang sama agar modul dapat diimpor dengan benar.

*(Jika Anda menggunakan Linux/macOS dan terdapat file binary, pastikan izin eksekusi aktif dengan perintah `chmod +x <nama-binary>`.)*

---

## 📂 2. Struktur Direktori Ekosistem (`package/`)

Repositori paket terbagi menjadi dua bagian utama: **`pack/`** (kumpulan pustaka/modul inti) dan **`pak/`** (kumpulan contoh aplikasi, demo, dan *template* proyek).

```text
package/
├── pack/   # Koleksi pustaka (libraries) dan modul Daya (.dya)
└── pak/    # Koleksi aplikasi demo, contoh kode, dan template proyek
```

---

## 🚀 3. Cara Penggunaan & Menjalankan Proyek

### A. Menjalankan Skrip `.dya`
Pastikan *runtime* / binary **Daya** sudah terpasang atau dapat diakses dari terminal. Untuk menjalankan contoh proyek atau server:

```bash
# Menjalankan contoh Hello World
daya package/pak/hello/main.dya

# Menjalankan Daya Web Server
daya package/pak/server/main.dya

# Menjalankan contoh server file statis
daya package/pak/serve/main.dya

# Menjalankan demo semua pustaka
daya package/pak/all_packs_demo/main.dya
```

> **Catatan:** Sesuaikan perintah `daya` di atas dengan nama binary/CLI resmi dari *portable server* atau compiler Daya yang ada di sistem Anda.

### B. Menjalankan Portable Server (Mode Lokal / Editor)
* **Mode Portable:** Gunakan *path* relatif atau variabel lingkungan (*environment variables*) dari folder proyek agar tidak bergantung pada *path* absolut komputer tertentu.
* **Integrasi LSP (VS Code / Open VSX):**
  1. Buka folder *workspace* yang memuat file `.dya` beserta direktori `pack/` dan `pak/`.
  2. Arahkan konfigurasi klien LSP di editor ke *command* atau *executable* *portable server* Anda (umumnya menggunakan mode `stdio` atau port/socket sesuai konfigurasi bawaan server).
  3. Buka `package/pak/hello/main.dya` untuk memverifikasi fitur *syntax highlighting*, diagnostik, atau *autocomplete*.

---

## 📦 4. Daftar Pustaka (`pack/`)

Berikut adalah kategori modul yang tersedia di dalam `package/pack/`:

### 1. Web Server, Jaringan & Keamanan
| Modul | Deskripsi |
| :--- | :--- |
| `router` | Sistem perutean (*routing*) untuk membangun API dan aplikasi web. |
| `middleware` | Penanganan *middleware* untuk permintaan/respons server. |
| `netlib` | Utilitas jaringan tingkat rendah dan komunikasi HTTP/socket. |
| `auth` | Modul manajemen autentikasi dan sesi pengguna. |
| `crypto` | Fungsi enkripsi, dekripsi, dan *hashing*. |
| `seclib` | Utilitas keamanan tambahan untuk proteksi aplikasi. |
| `validator` | Validasi input dan skema data. |

### 2. Antarmuka Pengguna (GUI & TUI) & Visual
| Modul | Deskripsi |
| :--- | :--- |
| `gui_modern` | Pustaka GUI modern kaya fitur dengan kustomisasi tinggi. |
| `gui_qt` | Integrasi antarmuka berbasis Qt. |
| `gui_kivy` | Dukungan GUI lintas platform berbasis Kivy. |
| `gui_toga` | Antarmuka *native* berbasis Toga. |
| `gui_tk` | Antarmuka ringan berbasis Tkinter. |
| `gui_simple` | Pustaka GUI sederhana untuk pembuatan aplikasi cepat. |
| `tui_modern` | Komponen *Text User Interface* (TUI) modern untuk terminal. |
| `theme` & `color_pal` | Manajemen tema dan palet warna untuk antarmuka. |
| `anim` | Pustaka animasi dan transisi visual. |
| `plot` | Pembuatan grafik dan visualisasi data. |

### 3. Data, Sistem & Utilitas
| Modul | Deskripsi |
| :--- | :--- |
| `dblib` | Antarmuka dan utilitas koneksi basis data (*database*). |
| `jsonlib` & `csvlib` | Parser dan pemrosesan file JSON serta CSV. |
| `fslib` & `oslib` | Operasi sistem file dan interaksi sistem operasi. |
| `env` | Pengelolaan variabel lingkungan (*environment variables*). |
| `sysinfo` | Mengambil informasi perangkat keras dan sistem. |
| `logger` | Sistem pencatatan log aplikasi. |
| `datetime` | Manipulasi tanggal dan waktu. |
| `strlib` | Utilitas lanjutan untuk manipulasi string. |
| `helper` & `builder` | Utilitas pembantu dan manajemen *build* proyek. |
| `health` | Pengecekan status kesehatan (*health check*) layanan/server. |
| `TEMPLATE` | Kerangka dasar untuk membuat modul `pack` baru. |

### 4. Matematika, Game, AI & Media
| Modul | Deskripsi |
| :--- | :--- |
| `mathlib` & `math_adv` | Fungsi matematika dasar hingga lanjutan. |
| `stats` & `finance` | Perhitungan statistik dan utilitas finansial. |
| `game_engine` & `gamelib` | Mesin dan pustaka dasar pembuatan game. |
| `llama` | Integrasi dengan model AI / LLM (Llama). |
| `tts` & `media` | Dukungan *Text-to-Speech* dan pengelolaan file media. |

---

## 🧪 5. Contoh Proyek & Demo (`pak/`)

Folder `package/pak/` berisi berbagai contoh implementasi nyata menggunakan bahasa **Daya**:

* **Server & Web:**
  * `server/` — Contoh implementasi *web server* lengkap menggunakan Daya.
  * `serve/` — Contoh penyajian file statis (`demo.txt`) melalui server.
  * `webview_app/` — Aplikasi desktop berbasis *WebView*.
* **Aplikasi Desktop, Terminal & Game:**
  * `gui_app/` — Contoh aplikasi berbasis GUI.
  * `tui_app/` — Contoh aplikasi berbasis terminal (TUI).
  * `game_gui/` — Game lengkap dengan antarmuka grafis.
  * `game_tui/` — Game berbasis teks/terminal.
* **Dasar Pemrograman Daya:**
  * `hello/` — Program klasik "Hello World" (`main.dya`).
  * `custom_var/` — Penggunaan variabel kustom.
  * `if/`, `loop/`, `input/`, `math/`, `string/` — Contoh dasar logika, perulangan, input pengguna, matematika, dan string.
* **Lainnya:**
  * `all_packs_demo/` — Demo menyeluruh yang menggabungkan berbagai pustaka di `pack/`.
  * `module_demo/` — Cara mengimpor dan menggunakan modul.
  * `stats_chart/` — Contoh visualisasi grafik statistik.
  * `custom_exe/` — Contoh pembuatan/konfigurasi *executable* kustom.

---

## 🛠️ 6. Troubleshooting Cepat

* **Server / perintah `daya` tidak ditemukan:** Pastikan binary sudah masuk ke `PATH` sistem, atau jalankan langsung dengan jalur relatifnya (misalnya `./daya`).
* **Modul di `pack/` tidak terbaca:** Pastikan Anda membuka/menjalankan perintah dari direktori utama (*workspace root*) proyek yang memuat folder `package/pack/`.
* **Server gagal berjalan di editor:** Periksa izin eksekusi binary, kecocokan versi runtime, dan lihat pesan error pada panel *Output* di editor Anda.

---

## 🤝 Kontribusi

Ingin membuat pustaka baru untuk ekosistem Daya? Anda dapat menyalin struktur dari `package/pack/TEMPLATE/main.dya` dan menyesuaikannya dengan kebutuhan Anda.

## 📄 Lisensi

Proyek ini didistribusikan di bawah lisensi sumber terbuka. Silakan periksa file lisensi pada repositori utama untuk informasi lebih lanjut.
