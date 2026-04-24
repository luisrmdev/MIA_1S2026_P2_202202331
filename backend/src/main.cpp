#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include "../include/parser.h"
#include "../include/disk_manager.h"
#include "../include/file_system.h"
#include "../include/user_manager.h"
#include "../include/file_manager.h"
#include "../include/httplib.h"
#include "../include/json.hpp"
#include <filesystem>

using json = nlohmann::json;

// Global buffer to capture cout
std::stringstream consoleBuffer;
std::streambuf* oldCoutBuffer = nullptr;

void startCapture() {
    consoleBuffer.str("");
    consoleBuffer.clear();
    oldCoutBuffer = std::cout.rdbuf(consoleBuffer.rdbuf());
}

std::string stopCapture() {
    if (oldCoutBuffer) {
        std::cout.rdbuf(oldCoutBuffer);
        oldCoutBuffer = nullptr;
    }
    return consoleBuffer.str();
}

void processScript(const std::string& script) {
    std::stringstream ss(script);
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        Command cmd = Parser::parse(line);
        if (cmd.name == "comment" || cmd.name.empty()) {
            std::cout << line << "\n"; continue;
        }

        std::cout << "\n> " << line << "\n";
        try {
            // login y logout SOLO se permiten desde los endpoints REST dedicados.
            // Si alguien los envía por la terminal, se rechaza para evitar duplicación de estado.
            if      (cmd.name == "login" || cmd.name == "logout") {
                std::cout << "Error: '" << cmd.name << "' solo se puede ejecutar desde el formulario web.\n";
            }
            else if (cmd.name == "mkdisk") DiskManager::mkdisk(cmd.params);
            else if (cmd.name == "rmdisk") DiskManager::rmdisk(cmd.params);
            else if (cmd.name == "fdisk")  DiskManager::fdisk(cmd.params);
            else if (cmd.name == "mount")  DiskManager::mount(cmd.params);
            else if (cmd.name == "unmount")DiskManager::unmount(cmd.params);
            else if (cmd.name == "mounted")DiskManager::mounted();
            else if (cmd.name == "mkfs")   FileSystem::mkfs(cmd.params);
            else if (cmd.name == "mkgrp")  UserManager::mkgrp(cmd.params);
            else if (cmd.name == "rmgrp")  UserManager::rmgrp(cmd.params);
            else if (cmd.name == "mkusr")  UserManager::mkusr(cmd.params);
            else if (cmd.name == "rmusr")  UserManager::rmusr(cmd.params);
            else if (cmd.name == "chgrp")  UserManager::chgrp(cmd.params);
            else if (cmd.name == "mkdir")  FileManager::mkdir(cmd.params);
            else if (cmd.name == "mkfile") FileManager::mkfile(cmd.params);
            else if (cmd.name == "cat")    std::cout << FileManager::cat(cmd.params);
            else if (cmd.name == "remove") FileManager::remove(cmd.params);
            else if (cmd.name == "rename") FileManager::rename(cmd.params);
            else if (cmd.name == "copy")   FileManager::copy(cmd.params);
            else if (cmd.name == "move")   FileManager::move(cmd.params);
            else if (cmd.name == "find")   FileManager::find(cmd.params);
            else if (cmd.name == "chmod")  FileManager::chmod(cmd.params);
            else if (cmd.name == "chown")  FileManager::chown(cmd.params);
            else if (cmd.name == "loss")   FileManager::loss(cmd.params);
            else if (cmd.name == "journaling") FileManager::journaling(cmd.params);
            else if (cmd.name == "rep")    FileManager::rep(cmd.params);
            else std::cout << "Error: Comando '" << cmd.name << "' no reconocido.\n";
        } catch(const std::exception& e) {
            std::cout << "Exception: " << e.what() << "\n";
        }
    }
}

int main() {
    httplib::Server svr;

    // Restaurar estado de montaje desde el archivo de persistencia.
    // Esto garantiza que si el servidor se reinicia accidentalmente,
    // las particiones previamente montadas estarán disponibles de inmediato.
    DiskManager::loadMountState();

    auto set_cors = [&](httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Content-Type");
    };

    svr.Options(R"(.*)", [&](const httplib::Request&, httplib::Response& res) {
        set_cors(res); res.status = 200;
    });

    svr.Post("/execute", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        std::string command = "";
        try {
            auto j = json::parse(req.body);
            if (j.contains("command") && j["command"].is_string())
                command = j["command"].get<std::string>();
        } catch (...) {
            res.status = 400;
            res.set_content(R"({"error": "Invalid JSON format"})", "application/json");
            return;
        }

        startCapture();
        if (!command.empty()) processScript(command);
        std::string output = stopCapture();

        json j_res; j_res["output"] = output;
        res.set_content(j_res.dump(), "application/json");
    });

    // ── POST /api/login — Único punto de entrada de autenticación ────────────
    svr.Post("/api/login", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        json j_res;
        try {
            auto j = json::parse(req.body);
            std::string user = j.value("user", "");
            std::string pass = j.value("pass", "");
            std::string id   = j.value("id",   "");

            if (user.empty() || pass.empty() || id.empty()) {
                res.status = 400;
                j_res["success"] = false;
                j_res["message"] = "Faltan campos: user, pass, id.";
                res.set_content(j_res.dump(), "application/json");
                return;
            }

            if (UserManager::session.active) {
                res.status = 409;
                j_res["success"] = false;
                j_res["message"] = "Ya existe una sesion activa para '" + UserManager::session.user + "'. Haz logout primero.";
                res.set_content(j_res.dump(), "application/json");
                return;
            }

            startCapture();
            std::map<std::string,std::string> params;
            params["user"] = user; params["pass"] = pass; params["id"] = id;
            UserManager::login(params);
            std::string output = stopCapture();

            if (UserManager::session.active) {
                j_res["success"]      = true;
                j_res["user"]         = UserManager::session.user;
                j_res["partition_id"] = UserManager::session.partition_id;
                j_res["message"]      = output;
            } else {
                res.status = 401;
                j_res["success"] = false;
                j_res["message"] = output.empty() ? "Credenciales incorrectas." : output;
            }
        } catch (...) {
            res.status = 400;
            j_res["success"] = false;
            j_res["message"] = "JSON invalido.";
        }
        res.set_content(j_res.dump(), "application/json");
    });

    // ── POST /api/logout — Destruye la sesión inmediatamente ─────────────────
    svr.Post("/api/logout", [&](const httplib::Request&, httplib::Response& res) {
        set_cors(res);
        json j_res;
        if (!UserManager::session.active) {
            j_res["success"] = false;
            j_res["message"] = "No hay sesion activa.";
        } else {
            std::string user = UserManager::session.user;
            UserManager::session = ActiveSession();
            j_res["success"] = true;
            j_res["message"] = "Sesion de '" + user + "' destruida.";
        }
        res.set_content(j_res.dump(), "application/json");
    });

    // ── GET /api/session — Estado de sesión actual ───────────────────────────
    svr.Get("/api/session", [&](const httplib::Request&, httplib::Response& res) {
        set_cors(res);
        json j;
        j["active"]       = UserManager::session.active;
        j["user"]         = UserManager::session.user;
        j["partition_id"] = UserManager::session.partition_id;
        res.set_content(j.dump(), "application/json");
    });

    svr.Get("/api/explorer", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        if (!req.has_param("id")) { res.status = 400; return; }
        std::string dp; int ps, pz;
        if (!DiskManager::getPartitionInfo(req.get_param_value("id"), dp, ps, pz)) {
            res.status = 404; return;
        }
        json tree = FileManager::buildTree(dp, ps, 0); // Root is inode 0
        res.set_content(tree.dump(), "application/json");
    });

    svr.Get("/api/disks", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        json disks = json::array();
        for (const auto& entry : std::filesystem::directory_iterator(".")) {
            if (entry.path().extension() == ".mia") {
                std::string path = entry.path().string();
                if (path.substr(0, 2) == "./") path = path.substr(2);
                FILE* f = fopen(path.c_str(), "rb");
                if (f) {
                    MBR mbr;
                    if (fread(&mbr, sizeof(MBR), 1, f) == 1) {
                        json disk;
                        disk["name"] = entry.path().filename().string();
                        disk["path"] = path;
                        disk["size"] = mbr.mbr_tamano;
                        disk["fit"] = std::string(1, mbr.dsk_fit);
                        json partitions = json::array();
                        for (int i=0; i<4; i++) {
                            if (mbr.mbr_partitions[i].part_status == '1') {
                                json p;
                                p["name"] = std::string(mbr.mbr_partitions[i].part_name);
                                p["type"] = std::string(1, mbr.mbr_partitions[i].part_type);
                                p["fit"] = std::string(1, mbr.mbr_partitions[i].part_fit);
                                p["size"] = mbr.mbr_partitions[i].part_s;
                                p["start"] = mbr.mbr_partitions[i].part_start;
                                
                                Superblock sb;
                                fseek(f, mbr.mbr_partitions[i].part_start, SEEK_SET);
                                if (fread(&sb, sizeof(Superblock), 1, f) == 1 && sb.s_magic == 0xEF53) {
                                    p["formatted"] = true;
                                    p["fs_type"] = sb.s_filesystem_type;
                                } else {
                                    p["formatted"] = false;
                                }
                                partitions.push_back(p);
                            }
                        }
                        disk["partitions"] = partitions;
                        disks.push_back(disk);
                    }
                    fclose(f);
                }
            }
        }
        res.set_content(disks.dump(), "application/json");
    });

    svr.Get("/api/ls", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        if (!req.has_param("path")) { res.status = 400; return; }
        std::string dp; int ps;
        if (req.has_param("disk") && req.has_param("start")) {
            dp = req.get_param_value("disk");
            ps = std::stoi(req.get_param_value("start"));
        } else if (req.has_param("id")) {
            int pz;
            if (!DiskManager::getPartitionInfo(req.get_param_value("id"), dp, ps, pz)) {
                res.status=404; return;
            }
        } else { res.status = 400; return; }
        
        FILE* check = fopen(dp.c_str(), "rb");
        if (!check) {
            res.status = 404; 
            json err; err["error"] = "Disk deleted or inaccessible";
            res.set_content(err.dump(), "application/json");
            return;
        }
        fclose(check);

        json arr = FileManager::listDir(dp, ps, req.get_param_value("path"));
        res.set_content(arr.dump(), "application/json");
    });

    svr.Get("/api/cat", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        if (!req.has_param("path")) { res.status=400; return; }
        std::string dp; int ps;
        if (req.has_param("disk") && req.has_param("start")) {
            dp = req.get_param_value("disk");
            ps = std::stoi(req.get_param_value("start"));
        } else if (req.has_param("id")) {
            int pz;
            if (!DiskManager::getPartitionInfo(req.get_param_value("id"), dp, ps, pz)) {
                res.status=404; return;
            }
        } else { res.status = 400; return; }

        FILE* check = fopen(dp.c_str(), "rb");
        if (!check) {
            res.status = 404; 
            json err; err["error"] = "Disk deleted or inaccessible";
            res.set_content(err.dump(), "application/json");
            return;
        }
        fclose(check);

        std::string cnt = FileManager::readFile(dp, ps, req.get_param_value("path"));
        json j; j["content"] = cnt;
        res.set_content(j.dump(), "application/json");
    });

    svr.Get("/api/reports", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        std::string dir = "/home/luisrmdev/Documentos/Manejo e implementación de archivos/Laboratorio/Proyecto 2/C++Disk-2.0/reports_output";
        json list = json::array();
        if (std::filesystem::exists(dir)) {
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                if (entry.is_regular_file()) {
                    json item;
                    item["name"] = entry.path().filename().string();
                    item["size"] = std::filesystem::file_size(entry.path());
                    // item["date"] = entry.last_write_time()... (complex to format in C++17)
                    list.push_back(item);
                }
            }
        }
        res.set_content(list.dump(), "application/json");
    });

    // Servir imágenes de reportes estáticamente
    svr.set_mount_point("/api/view_report", "/home/luisrmdev/Documentos/Manejo e implementación de archivos/Laboratorio/Proyecto 2/C++Disk-2.0/reports_output");

    svr.Get("/api/journaling", [&](const httplib::Request& req, httplib::Response& res) {
        set_cors(res);
        if (!req.has_param("id")) {
            res.status = 400;
            json err; err["error"] = "Missing partition id";
            res.set_content(err.dump(), "application/json");
            return;
        }
        std::string id = req.get_param_value("id");
        std::string dp; int ps, pz;
        if (!DiskManager::getPartitionInfo(id, dp, ps, pz)) {
            res.status = 400;
            json err; err["error"] = "Partition not mounted";
            res.set_content(err.dump(), "application/json");
            return;
        }

        // Verify EXT3
        FILE* f = fopen(dp.c_str(), "rb");
        if (!f) { res.status = 404; return; }
        Superblock sb; fseek(f, ps, SEEK_SET); fread(&sb, sizeof(Superblock), 1, f);
        fclose(f);
        if (sb.s_filesystem_type != 3) {
            res.status = 400;
            json err; err["error"] = "not_ext3";
            res.set_content(err.dump(), "application/json");
            return;
        }

        json entries = FileManager::getJournalingJson(id);
        res.set_content(entries.dump(), "application/json");
    });

    std::cout << "========================================\n";
    std::cout << "    C++Disk-2.0 REST API (Port 8080)    \n";
    std::cout << "========================================\n";

    if (!svr.listen("0.0.0.0", 8080)) {
        std::cerr << "Error: Cannot listen on 8080.\n";
        return 1;
    }
    return 0;
}
