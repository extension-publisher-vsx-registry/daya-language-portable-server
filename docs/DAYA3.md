# Daya 3 — Windows, Linux, macOS

## Pasang
- **Windows:** jalankan `daya-setup-win64.exe` (tanpa hak admin). Buka terminal baru, ketik `daya -v`.
- **Linux / macOS:** `tar -xzf daya-3.0-<os>.tar.gz && cd daya-3.0-<os> && ./install.sh`
- macOS: binary tidak ditandatangani Apple. Jika diblokir, buka System Settings > Privacy & Security > Open Anyway.

## Perintah
    daya app.dya                  menjalankan skrip
    daya repl                     mode interaktif
    daya -c "print(2**10)"
    daya build app.dya dist/app --target all
    daya install https://github.com/user/repo

## Sintaks
Blok boleh memakai indentasi (gaya Python) atau `end` (gaya lama). Komentar: `#` atau `;`.

- `if / elif / else`, `while`, `for x in ...`, `break`, `continue`, `pass`
- `def` / `mod`, `return` / `ret`, nilai default, `global`
- `try / except e`, `raise "pesan"`
- list `[1,2]`, dict `{"a": 1}`, slicing `s[1:3]`, indeks negatif, f-string `f"{x}"`
- Fungsi: len str int float bool type abs min max sum sorted reversed range enumerate zip list dict
  round ord chr any all map filter sqrt pow sin cos tan log floor ceil pi random randint choice
  shuffle time now exit args getenv setenv platform read_file write_file append_file exists isdir
  listdir mkdir remove rename cwd chdir json_parse json_dump http_get http_post shell db_query db_run
- Metode string: upper lower strip split splitlines join replace find count startswith endswith
  isdigit isalpha zfill ljust rjust center format
- Metode list: append extend pop insert remove index count sort reverse clear copy
- Metode dict: get keys values items pop update clear

### Beda dengan Python
- `/` antara dua bilangan bulat menghasilkan bilangan bulat (perilaku Daya lama). Pakai `2.0` untuk desimal.
- `True`/`False` bernilai `1`/`0`.
- Belum ada `class`, `lambda`, comprehension, tuple asli, argumen keyword, atau pengelola paket eksternal.
- Variabel yang diisi di dalam fungsi bersifat lokal; pakai `global nama` untuk mengubah yang di luar.
  (Di Daya Windows lama semua variabel global.)

## Paket baru (`package/pack`)
collections, textutil, jsonfile, httpclient, randomlib, mathx, paths, timeit, webapp, npmlib, laravel, todo_db

## Kompilasi
`daya build <skrip> <output> [terminal|gui|web] [ikon.png]`

Yang ikut dibungkus otomatis: skrip, paket yang di-`import`, `public/`, serta `assets/ icon/ sound/`
bila disebut di skrip. Tambahan: `--add folder`. Target: windows-x64, linux-x64, linux-arm64,
macos-x64, macos-arm64, all. Output berakhiran `.app` menjadi bundel aplikasi macOS.

Saat dijalankan, isi aplikasi diekstrak ke folder data pengguna (`DayaApps/<nama>` atau
`~/.local/share/daya-apps/<nama>`). Saat diperbarui, `data/`, `storage/`, `.env`, `*.sqlite` tidak ditimpa.

## Laravel dan npm
Lihat `package/pak/laravel_npm`. Di folder proyek:

    daya build main.dya dist/myapp --with-project

Komputer tujuan **tetap harus punya PHP + Composer (Laravel) dan Node.js (npm)**; Daya tidak membawanya.
Saat pertama jalan: `composer install` bila `vendor/` tidak ada, `.env` dibuat dari `.env.example`,
`npm install` (termasuk postinstall/patch-package), lalu `php artisan serve` dan `npm run dev`.
`.env` tidak ikut dibungkus kecuali `--with-env`.

patch-package: `npm_patch("nama-paket")` membuat patch, `npm_patch()` menerapkannya.

## Keamanan
`/api/sys/run`, `/api/pkg/install` dan alat jaringan hanya menerima permintaan dari komputer itu sendiri.
Folder `srv_dir` tidak menyajikan file tersembunyi, `.php`, `.dya`, `.sqlite`, `.env`, `.pem`, `.key`.

## Daya 3.0: membuat API

    def halo(req):
        return {"pesan": "Halo " + req["params"]["nama"]}

    api_get("/halo/:nama", halo)
    srv_listen(8080)

- Route: `api_get api_post api_put api_patch api_delete`, `api_route(method, path, fn)`, `api_cors(origin)`
- `req`: `method path params query headers body json ip`
- Balasan: dict/list menjadi JSON, string menjadi teks, `reply(status, body, headers)` untuk status lain
- Klien HTTP: `http_request(method, url, body, headers)` menghasilkan `{status, ok, body}` (butuh `curl`)
- Keamanan: `password_hash password_verify jwt_sign jwt_verify sha256 hmac_sha256 random_token secure_randint`
- `url_encode`

Handler dijalankan satu per satu. Jangan memanggil server sendiri dari dalam handler (akan menunggu sampai batas waktu).
Bila skrip memakai `srv_listen_bg`, request dilayani saat skrip sedang `sleep`, menunggu HTTP, atau `input`.
Server hanya menerima HTTP biasa; untuk internet, pasang di belakang reverse proxy ber-HTTPS.
Set `DAYA_SECRET` agar token login tetap berlaku setelah server dinyalakan ulang.

## Paket 3.0
| Paket | Isi |
|---|---|
| api | `api_ok api_created api_fail api_not_found api_body api_missing api_healthcheck` |
| rest | `rest_resource(path, tabel, field)`: CRUD SQLite otomatis |
| auth | `auth_routes`, `auth_user(req)`: daftar, login, JWT |
| httpclient | `fetch put_json delete_url bearer build_url fetch_retry` |
| env | `dotenv app_port db_path save_env` |
| middleware | `rate_ok(req, batas, detik)` |
| testing | `assert_eq assert_true test_summary` |
| cache, cli, migrate | cache dengan TTL, argumen baris perintah, migrasi database |

Contoh: `daya package/pak/api_server/main.dya` lalu `daya package/pak/api_client/main.dya`.
Tes: `daya tests/test.dya`.
