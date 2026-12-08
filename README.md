# Sistem PPDB Online — C++ Backend + Web UI

Aplikasi penerimaan peserta didik baru mengikuti diagram yang diberikan:
- Calon siswa mengisi formulir, mengunggah dokumen, dan mengirim pendaftaran.
- Admin melihat data, memeriksa berkas secara administratif, lalu mengubah status menjadi Menunggu Verifikasi / Diterima / Ditolak.
- Calon siswa mengecek status menggunakan nomor pendaftaran.
- Database SQLite memiliki tabel `calon_siswa`, `admin`, dan `pendaftaran`, dengan relasi FK.

## Teknologi
- Backend: C++17 + Crow (HTTP API)
- Database: SQLite
- Frontend: HTML, CSS, JavaScript (responsive)
- Build: CMake + vcpkg

## Menjalankan (Windows / macOS / Linux)

1. Pasang Git, CMake, compiler C++17, dan vcpkg.
2. Dari folder proyek, jalankan:
   ```bash
   vcpkg install
   cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=[PATH_KE_VCPKG]/scripts/buildsystems/vcpkg.cmake
   cmake --build build --config Release
   ```
3. Jalankan server dari folder proyek:
   - Linux/macOS: `./build/ppdb_server`
   - Windows: `build\\Release\\ppdb_server.exe`
4. Buka `http://localhost:8080`.

Jika menggunakan Linux Debian/Ubuntu, alternatif dependensi tersedia melalui paket Crow dan SQLite dari repositori distro, atau gunakan vcpkg seperti langkah di atas.

## Akun demo admin
- Username: `admin`
- Password: `admin123`

Ganti kredensial sebelum dipakai sungguhan melalui environment:
- `PPDB_ADMIN_USER`
- `PPDB_ADMIN_PASS`

## Struktur folder
```
ppdb-cpp-web/
  CMakeLists.txt
  vcpkg.json
  src/main.cpp
  public/index.html
  public/style.css
  public/app.js
  data/       (dibuat otomatis)
  uploads/    (dibuat otomatis)
```

## Endpoint API
- `GET /api/health`
- `POST /api/register`
- `GET /api/registration/{nomor_pendaftaran}`
- `POST /api/admin/login`
- `GET /api/admin/stats` (Bearer token)
- `GET /api/admin/registrations` (Bearer token)
- `PATCH /api/admin/registrations/{id}` (Bearer token)

Contoh payload pendaftaran:
```json
{
  "nama": "Nama Calon Siswa",
  "alamat": "Alamat lengkap",
  "email": "nama@email.com",
  "telepon": "08123456789",
  "asal_sekolah": "SMP ...",
  "dokumen": []
}
```

## Catatan keamanan & produksi
Versi ini adalah fondasi proyek/demo akademik yang bisa dijalankan lokal. Sebelum dipublikasikan ke internet:
- Terapkan hashing password (Argon2/bcrypt), session/token acak yang kedaluwarsa, dan HTTPS.
- Tambahkan CSRF/rate limiting, validasi file berdasarkan MIME dan konten, antivirus scanning, serta batas ukuran request di server.
- Dokumen upload perlu akses privat dan endpoint admin khusus untuk melihat/mengunduh berkas. Saat ini file disimpan lokal dan metadata dokumen tercatat di database; halaman admin versi awal menampilkan data pendaftar, belum menyediakan preview berkas.
- Sesuaikan persyaratan, jadwal, kuota, dan kebijakan seleksi dengan sekolah.
- Atur backup database dan kebijakan retensi data pribadi.

## Deploy demo gratis ke Render menggunakan Docker

Proyek ini menyertakan `Dockerfile` untuk Render Web Service (Docker).
Ini cocok untuk demo/tugas, bukan untuk menyimpan data pendaftaran sungguhan.

1. Unggah seluruh isi folder proyek ke sebuah repository GitHub.
2. Di Render pilih **New +** -> **Web Service** -> hubungkan repository tersebut.
3. Pilih **Runtime: Docker** (Render akan membaca `Dockerfile`).
4. Pilih paket **Free**.
5. Tambahkan environment variables:
   - `PPDB_ADMIN_USER` = username admin pilihan sendiri
   - `PPDB_ADMIN_PASS` = password admin yang kuat
   - `PPDB_ADMIN_TOKEN` = token rahasia acak yang panjang
6. Deploy. Setelah berhasil, Render memberikan URL `https://nama-layanan.onrender.com`.

Render Free akan menidurkan layanan setelah sekitar 15 menit tanpa trafik.
Permintaan berikutnya dapat membutuhkan sekitar satu menit untuk bangun.
File lokal termasuk SQLite `data/ppdb.db` dan berkas dalam `uploads/` dapat hilang
saat service restart, spin down, atau redeploy. Jangan gunakan deployment gratis
ini untuk penerimaan siswa sungguhan atau mengumpulkan dokumen pribadi.

Untuk penggunaan sekolah sungguhan, pindahkan database ke penyimpanan persisten
(misalnya database terkelola yang sesuai), simpan dokumen di object storage privat,
tambahkan autentikasi aman, pembatasan akses dokumen, backup, dan uji keamanan.


## Deploy demo gratis ke Render (Docker)

1. Push seluruh isi folder proyek ke repository GitHub.
2. Di Render pilih **New + > Web Service**, hubungkan repository tersebut.
3. Pada Runtime pilih **Docker** dan plan **Free**.
4. Tambahkan Environment Variables `PPDB_ADMIN_USER` dan `PPDB_ADMIN_PASS` dengan nilai demo yang kuat dan unik.
5. Deploy. Render akan membuat alamat `https://nama-service.onrender.com`.

**Peringatan:** layanan Render Free akan tidur setelah 15 menit tanpa trafik dan filesystem-nya sementara. Database SQLite lokal serta file upload dapat hilang saat service tidur, restart, atau deploy ulang. Gunakan hanya data dummy untuk demonstrasi; jangan masukkan data pribadi calon siswa sungguhan. Paket ini belum siap untuk PPDB produksi. Untuk penggunaan sekolah sungguhan, pindahkan database ke penyimpanan persisten, simpan dokumen di object storage privat, dan selesaikan pengamanan autentikasi serta akses dokumen.
