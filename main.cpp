#include "crow.h"
#include <sqlite3.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <string>
#include <vector>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <mutex>
#include <random>

namespace fs = std::filesystem;
static sqlite3* db = nullptr;
static std::mutex db_mutex;
static const std::string ADMIN_USER = std::getenv("PPDB_ADMIN_USER") ? std::getenv("PPDB_ADMIN_USER") : "admin";
static const std::string ADMIN_PASS = std::getenv("PPDB_ADMIN_PASS") ? std::getenv("PPDB_ADMIN_PASS") : "admin123";
static const std::string TOKEN = std::getenv("PPDB_ADMIN_TOKEN") ? std::getenv("PPDB_ADMIN_TOKEN") : "ganti-token-sebelum-deploy";

void exec_sql(const char* sql) {
    char* err = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        std::cerr << "SQLite: " << (err ? err : "unknown error") << "\n";
        sqlite3_free(err);
    }
}
std::string now_date() {
    std::time_t t = std::time(nullptr);
    std::tm tm = *std::localtime(&t);
    std::ostringstream s; s << std::put_time(&tm, "%Y-%m-%d");
    return s.str();
}
std::string make_code(int id) {
    std::ostringstream s; s << "PPDB-" << now_date().substr(0,4) << "-" << std::setw(5) << std::setfill('0') << id;
    return s.str();
}
bool authorized(const crow::request& req) {
    auto h = req.get_header_value("Authorization");
    return h == "Bearer " + TOKEN;
}
std::string safe_ext(const std::string& name) {
    auto p = name.find_last_of('.');
    if (p == std::string::npos) return ".bin";
    std::string ext = name.substr(p);
    if (ext.size() > 8) return ".bin";
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    if (ext != ".pdf" && ext != ".jpg" && ext != ".jpeg" && ext != ".png") return ".bin";
    return ext;
}
std::string decode64(const std::string& in) {
    static const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out; int val=0, valb=-8;
    for (unsigned char c : in) {
        if (c=='=') break;
        auto pos=chars.find(c); if(pos==std::string::npos) continue;
        val=(val<<6)+(int)pos; valb+=6;
        if(valb>=0){ out.push_back(char((val>>valb)&0xFF)); valb-=8; }
    }
    return out;
}
void init_db() {
    fs::create_directories("data");
    fs::create_directories("uploads");
    if (sqlite3_open("data/ppdb.db", &db) != SQLITE_OK) throw std::runtime_error("Tidak dapat membuka database");
    exec_sql("PRAGMA foreign_keys = ON;");
    exec_sql(R"SQL(
      CREATE TABLE IF NOT EXISTS calon_siswa (
        id_siswa INTEGER PRIMARY KEY AUTOINCREMENT,
        nama TEXT NOT NULL, alamat TEXT NOT NULL, email TEXT NOT NULL,
        telepon TEXT NOT NULL, tempat_lahir TEXT, tanggal_lahir TEXT,
        jenis_kelamin TEXT, asal_sekolah TEXT, dokumen TEXT DEFAULT '[]'
      );
      CREATE TABLE IF NOT EXISTS admin (
        id_admin INTEGER PRIMARY KEY AUTOINCREMENT,
        nama TEXT NOT NULL, username TEXT UNIQUE NOT NULL
      );
      CREATE TABLE IF NOT EXISTS pendaftaran (
        id_pendaftaran INTEGER PRIMARY KEY AUTOINCREMENT,
        id_siswa INTEGER NOT NULL,
        id_admin INTEGER,
        tanggal TEXT NOT NULL,
        status TEXT NOT NULL DEFAULT 'Menunggu Verifikasi',
        nomor_pendaftaran TEXT UNIQUE,
        catatan TEXT DEFAULT '',
        FOREIGN KEY(id_siswa) REFERENCES calon_siswa(id_siswa),
        FOREIGN KEY(id_admin) REFERENCES admin(id_admin)
      );
      INSERT OR IGNORE INTO admin(id_admin,nama,username) VALUES(1,'Administrator','admin');
    )SQL");
}
int scalar_count(const char* sql) {
    sqlite3_stmt* st=nullptr;
    sqlite3_prepare_v2(db,sql,-1,&st,nullptr);
    int value=0;
    if(sqlite3_step(st)==SQLITE_ROW) value=sqlite3_column_int(st,0);
    sqlite3_finalize(st);
    return value;
}
crow::json::wvalue query_rows(const char* sql) {
    crow::json::wvalue arr = crow::json::wvalue::list();
    sqlite3_stmt* st=nullptr; sqlite3_prepare_v2(db,sql,-1,&st,nullptr);
    int i=0;
    while(sqlite3_step(st)==SQLITE_ROW) {
        crow::json::wvalue row;
        int n=sqlite3_column_count(st);
        for(int c=0;c<n;c++) {
            const char* k=sqlite3_column_name(st,c);
            const unsigned char* v=sqlite3_column_text(st,c);
            row[k]=v ? reinterpret_cast<const char*>(v) : "";
        }
        arr[i++]=std::move(row);
    }
    sqlite3_finalize(st); return arr;
}
int main() {
    try { init_db(); } catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
    crow::SimpleApp app;

    CROW_ROUTE(app, "/api/health")([]{ return crow::json::wvalue{{"ok",true},{"service","PPDB C++ API"}}; });

    CROW_ROUTE(app, "/api/register").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req){
        std::lock_guard<std::mutex> lock(db_mutex);
        auto body=crow::json::load(req.body);
        if(!body) return crow::response(400,"JSON tidak valid");
        auto get=[&](const char* k)->std::string { return body.has(k) ? body[k].s() : ""; };
        std::string nama=get("nama"), alamat=get("alamat"), email=get("email"), telepon=get("telepon");
        if(nama.empty()||alamat.empty()||email.empty()||telepon.empty()) return crow::response(400,"Nama, alamat, email, dan telepon wajib diisi.");
        crow::json::wvalue saved=crow::json::wvalue::list();
        if(body.has("dokumen") && body["dokumen"].t()==crow::json::type::List) {
            fs::create_directories("uploads");
            int idx=0;
            for(const auto& d: body["dokumen"]) {
                std::string filename=d.has("nama")?d["nama"].s():"dokumen";
                std::string data=d.has("data")?d["data"].s():"";
                auto comma=data.find(',');
                if(comma!=std::string::npos) data=data.substr(comma+1);
                std::string decoded=decode64(data);
                if(decoded.size()>8*1024*1024) continue;
                std::string stored="uploads/"+std::to_string(std::time(nullptr))+"_"+std::to_string(idx++)+safe_ext(filename);
                std::ofstream out(stored,std::ios::binary); out.write(decoded.data(),decoded.size()); out.close();
                crow::json::wvalue item; item["nama"]=filename; item["file"]=stored; saved[idx-1]=std::move(item);
            }
        }
        crow::json::wvalue docs=saved;
        std::string docs_json=docs.dump();
        sqlite3_stmt* st=nullptr;
        const char* ins="INSERT INTO calon_siswa(nama,alamat,email,telepon,tempat_lahir,tanggal_lahir,jenis_kelamin,asal_sekolah,dokumen) VALUES(?,?,?,?,?,?,?,?,?)";
        sqlite3_prepare_v2(db,ins,-1,&st,nullptr);
        std::string tempat=get("tempat_lahir"), tgl=get("tanggal_lahir"), jk=get("jenis_kelamin"), sekolah=get("asal_sekolah");
        const std::string vals[]={nama,alamat,email,telepon,tempat,tgl,jk,sekolah,docs_json};
        for(int i=0;i<9;i++) sqlite3_bind_text(st,i+1,vals[i].c_str(),-1,SQLITE_TRANSIENT);
        if(sqlite3_step(st)!=SQLITE_DONE){sqlite3_finalize(st);return crow::response(500,"Gagal menyimpan calon siswa");}
        int sid=(int)sqlite3_last_insert_rowid(db); sqlite3_finalize(st);
        sqlite3_prepare_v2(db,"INSERT INTO pendaftaran(id_siswa,tanggal,status,nomor_pendaftaran) VALUES(?,?,?,?)",-1,&st,nullptr);
        std::string date=now_date(), code=make_code(sid), status="Menunggu Verifikasi";
        sqlite3_bind_int(st,1,sid); sqlite3_bind_text(st,2,date.c_str(),-1,SQLITE_TRANSIENT);
        sqlite3_bind_text(st,3,status.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,4,code.c_str(),-1,SQLITE_TRANSIENT);
        bool ok=sqlite3_step(st)==SQLITE_DONE; sqlite3_finalize(st);
        if(!ok) return crow::response(500,"Gagal membuat pendaftaran");
        crow::json::wvalue result; result["success"]=true; result["nomor_pendaftaran"]=code; result["status"]=status;
        return crow::response(201,result);
    });

    CROW_ROUTE(app, "/api/registration/<string>").methods(crow::HTTPMethod::GET)
    ([](const std::string& code){
        std::lock_guard<std::mutex> lock(db_mutex);
        sqlite3_stmt* st=nullptr;
        const char* sql="SELECT p.nomor_pendaftaran,p.tanggal,p.status,p.catatan,s.nama,s.asal_sekolah FROM pendaftaran p JOIN calon_siswa s ON s.id_siswa=p.id_siswa WHERE p.nomor_pendaftaran=?";
        sqlite3_prepare_v2(db,sql,-1,&st,nullptr); sqlite3_bind_text(st,1,code.c_str(),-1,SQLITE_TRANSIENT);
        if(sqlite3_step(st)!=SQLITE_ROW){sqlite3_finalize(st);return crow::response(404,"Nomor pendaftaran tidak ditemukan");}
        crow::json::wvalue r;
        const char* keys[]={"nomor_pendaftaran","tanggal","status","catatan","nama","asal_sekolah"};
        for(int i=0;i<6;i++){const unsigned char* v=sqlite3_column_text(st,i);r[keys[i]]=v?reinterpret_cast<const char*>(v):"";}
        sqlite3_finalize(st); return crow::response(r);
    });

    CROW_ROUTE(app, "/api/admin/login").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req){
        auto b=crow::json::load(req.body); if(!b) return crow::response(400,"JSON tidak valid");
        std::string u=b.has("username")?b["username"].s():"", p=b.has("password")?b["password"].s():"";
        if(u!=ADMIN_USER||p!=ADMIN_PASS) return crow::response(401,"Username atau password salah");
        crow::json::wvalue r; r["success"]=true; r["token"]=TOKEN; r["nama"]="Administrator"; return crow::response(r);
    });

    CROW_ROUTE(app, "/api/admin/stats").methods(crow::HTTPMethod::GET)
    ([](const crow::request& req){
        if(!authorized(req)) return crow::response(401,"Unauthorized");
        std::lock_guard<std::mutex> lock(db_mutex);
        crow::json::wvalue r;
        r["total"]=scalar_count("SELECT COUNT(*) FROM pendaftaran");
        r["menunggu"]=scalar_count("SELECT COUNT(*) FROM pendaftaran WHERE status='Menunggu Verifikasi'");
        r["diterima"]=scalar_count("SELECT COUNT(*) FROM pendaftaran WHERE status='Diterima'");
        r["ditolak"]=scalar_count("SELECT COUNT(*) FROM pendaftaran WHERE status='Ditolak'");
        return crow::response(r);
    });

    CROW_ROUTE(app, "/api/admin/registrations").methods(crow::HTTPMethod::GET)
    ([](const crow::request& req){
        if(!authorized(req)) return crow::response(401,"Unauthorized");
        std::lock_guard<std::mutex> lock(db_mutex);
        auto rows=query_rows("SELECT p.id_pendaftaran,p.nomor_pendaftaran,p.tanggal,p.status,p.catatan,s.nama,s.alamat,s.email,s.telepon,s.asal_sekolah,s.dokumen FROM pendaftaran p JOIN calon_siswa s ON s.id_siswa=p.id_siswa ORDER BY p.id_pendaftaran DESC");
        return crow::response(rows);
    });

    CROW_ROUTE(app, "/api/admin/registrations/<int>").methods(crow::HTTPMethod::PATCH)
    ([](const crow::request& req,int id){
        if(!authorized(req)) return crow::response(401,"Unauthorized");
        auto b=crow::json::load(req.body); if(!b) return crow::response(400,"JSON tidak valid");
        std::string status=b.has("status")?b["status"].s():"", catatan=b.has("catatan")?b["catatan"].s():"";
        if(status!="Menunggu Verifikasi"&&status!="Diterima"&&status!="Ditolak") return crow::response(400,"Status tidak valid");
        std::lock_guard<std::mutex> lock(db_mutex);
        sqlite3_stmt* st=nullptr;
        sqlite3_prepare_v2(db,"UPDATE pendaftaran SET status=?,catatan=?,id_admin=1 WHERE id_pendaftaran=?",-1,&st,nullptr);
        sqlite3_bind_text(st,1,status.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,catatan.c_str(),-1,SQLITE_TRANSIENT); sqlite3_bind_int(st,3,id);
        bool ok=sqlite3_step(st)==SQLITE_DONE && sqlite3_changes(db)>0; sqlite3_finalize(st);
        if(!ok) return crow::response(404,"Data pendaftaran tidak ditemukan");
        return crow::response(crow::json::wvalue{{"success",true}});
    });

    CROW_ROUTE(app, "/")([]{
        std::ifstream f(std::string(PPDB_PUBLIC_DIR)+"/index.html");
        if(!f) return crow::response(404,"Frontend tidak ditemukan");
        std::stringstream s; s<<f.rdbuf(); crow::response r(s.str()); r.set_header("Content-Type","text/html; charset=utf-8"); return r;
    });
    CROW_ROUTE(app, "/<path>")([](const std::string& path){
        if(path.find("..")!=std::string::npos) return crow::response(403);
        fs::path p=fs::path(PPDB_PUBLIC_DIR)/path;
        if(!fs::exists(p)||!fs::is_regular_file(p)) return crow::response(404);
        std::ifstream f(p,std::ios::binary); std::stringstream s; s<<f.rdbuf();
        crow::response r(s.str());
        auto ext=p.extension().string();
        if(ext==".css") r.set_header("Content-Type","text/css");
        else if(ext==".js") r.set_header("Content-Type","application/javascript");
        else if(ext==".svg") r.set_header("Content-Type","image/svg+xml");
        else r.set_header("Content-Type","application/octet-stream");
        return r;
    });

    int port=8080; if(std::getenv("PORT")) port=std::atoi(std::getenv("PORT"));
    std::cout<<"PPDB berjalan di http://localhost:"<<port<<"\n";
    app.bindaddr("0.0.0.0").port(port).multithreaded().run();
}
