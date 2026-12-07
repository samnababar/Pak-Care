#include "httplib.h"
#include "database.hpp"
#include "password.hpp"
#include "models.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iomanip>
#include <map>
#include <random>
#include <sstream>
#include <filesystem>
#include <mutex>
#include <chrono>
#include <cstring>
#include <cstdlib>

using json = nlohmann::json;
using namespace pakcare;

struct Session {
    int userId;
    std::string role;
    std::string name;
    std::chrono::steady_clock::time_point expiresAt;
};

static std::map<std::string, Session> sessions;
static std::mutex sessionsMutex;
static constexpr std::chrono::minutes sessionLifetime{60};

std::string randomToken() {
    std::random_device rd;
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (int i = 0; i < 8; ++i) out << std::setw(8) << rd();
    return out.str();
}

void setJsonHeaders(httplib::Response& res) {
    res.set_header("Content-Type", "application/json");
    res.set_header("Access-Control-Allow-Origin", "*");
    res.set_header("Access-Control-Allow-Headers", "Content-Type, Authorization, X-Session-Token");
    res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
}

bool authorized(const httplib::Request& req, const std::string& requiredRole,
                Session& session) {
    std::string token;
    if (req.has_header("Authorization")) {
        token = req.get_header_value("Authorization");
        if (token.rfind("Bearer ", 0) == 0) token = token.substr(7);
    } else if (req.has_header("X-Session-Token")) {
        token = req.get_header_value("X-Session-Token");
    }
    std::lock_guard<std::mutex> lock(sessionsMutex);
    auto it = sessions.find(token);
    if (it == sessions.end()) return false;
    if (it->second.expiresAt <= std::chrono::steady_clock::now()) {
        sessions.erase(it);
        return false;
    }
    if (!requiredRole.empty() && it->second.role != requiredRole) return false;
    session = it->second;
    return true;
}

void logAction(DatabaseManager& db, int userId, const std::string& action,
               const std::string& details) {
    db.execute("INSERT INTO activity_logs(user_id,action,details) VALUES(?,?,?)",
               {userId ? std::to_string(userId) : "", action, details});
    std::ofstream log("activity.log", std::ios::app);
    if (log) log << action << " | " << details << "\n";
}

std::string readTextFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return "";
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

int main() {
    try {
        std::filesystem::create_directories("backend/database");
        DatabaseManager db("backend/database/pakcare.sqlite");
        db.initialize();

        auto existingAdmin = db.executeQuery(
            "SELECT id FROM users WHERE email=?",
            {"admin@pakcare.pk"});
        const char* adminPassword = std::getenv("PAKCARE_ADMIN_PASSWORD");
        if (existingAdmin.empty()) {
            if (adminPassword && std::strlen(adminPassword) >= 12) {
                db.execute("INSERT INTO users(name,email,password_hash,phone,city,address,role) VALUES(?,?,?,?,?,?,?)",
                           {"PakCare Administrator","admin@pakcare.pk",
                            createPasswordHash(adminPassword),"","Pakistan","PakCare","admin"});
                std::cout << "Initial administrator created from PAKCARE_ADMIN_PASSWORD.\n";
            } else {
                std::cout << "No initial administrator created. Set PAKCARE_ADMIN_PASSWORD (12+ characters) before first startup.\n";
            }
        } else if (adminPassword && std::strlen(adminPassword) >= 12) {
            db.execute("UPDATE users SET password_hash=?,role='admin' WHERE email='admin@pakcare.pk'",
                       {createPasswordHash(adminPassword)});
        }

        httplib::Server server;
        server.Options(R"(.*)", [](const httplib::Request&, httplib::Response& res) {
            setJsonHeaders(res); res.status = 204;
        });

        server.Get("/", [](const httplib::Request&, httplib::Response& res) {
            std::string body = readTextFile("frontend/index.html");
            res.set_content(body.empty() ? "Frontend file not found" : body,
                            body.empty() ? "text/plain" : "text/html");
        });

        server.Get("/api/contacts", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            std::string province = req.has_param("province") ? req.get_param_value("province") : "";
            std::string district = req.has_param("district") ? req.get_param_value("district") : "";
            std::string city = req.has_param("city") ? req.get_param_value("city") : "";
            std::string category = req.has_param("category") ? req.get_param_value("category") : "";
            std::string search = req.has_param("search") ? req.get_param_value("search") : "";

            std::string sql = "SELECT * FROM emergency_contacts WHERE 1=1";
            std::vector<std::string> params;
            if (!province.empty()) {
                sql += " AND (province=? OR nationwide=1)";
                params.push_back(province);
            }
            if (!district.empty()) {
                sql += " AND district=?";
                params.push_back(district);
            }
            if (!city.empty()) {
                sql += " AND city=?";
                params.push_back(city);
            }
            if (!category.empty()) {
                sql += " AND category=?";
                params.push_back(category);
            }
            if (!search.empty()) {
                sql += " AND (name LIKE ? OR source LIKE ? OR coverage LIKE ?)";
                params.push_back("%"+search+"%");
                params.push_back("%"+search+"%");
                params.push_back("%"+search+"%");
            }
            sql += " ORDER BY category,name";
            res.set_content(db.executeQuery(sql, params).dump(), "application/json");
        });

        auto emergencyContactCrud = [&db](const httplib::Request& req, httplib::Response& res, const std::string& method) {
            setJsonHeaders(res); Session s;
            if (!authorized(req, "admin", s)) {
                res.status = 403;
                res.set_content("{\"error\":\"Admin access required\"}", "application/json");
                return;
            }
            try {
                if (method == "DELETE") {
                    db.execute("DELETE FROM emergency_contacts WHERE id=?", {req.path_params.at("id")});
                    logAction(db, s.userId, "EMERGENCY_CONTACT_DELETED", req.path_params.at("id"));
                    res.set_content("{\"message\":\"Emergency contact deleted\"}", "application/json");
                    return;
                }
                auto b = json::parse(req.body);
                std::vector<std::string> params = {
                    b.value("name",""), b.value("category",""), b.value("number",""),
                    b.value("province",""), b.value("district",""), b.value("city",""),
                    b.value("coverage",""), b.value("source",""), b.value("source_url",""),
                    b.value("verification_status","Unverified"), b.value("verification_date",""),
                    b.value("demo",false) ? "1" : "0",
                    b.value("nationwide",false) ? "1" : "0"
                };
                if (method == "POST") {
                    db.execute("INSERT INTO emergency_contacts(name,category,number,province,district,city,coverage,source,source_url,verification_status,verification_date,demo,nationwide) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)", params);
                    logAction(db, s.userId, "EMERGENCY_CONTACT_CREATED", b.value("name",""));
                    res.status = 201;
                    res.set_content("{\"message\":\"Emergency contact added\"}", "application/json");
                } else {
                    params.push_back(req.path_params.at("id"));
                    db.execute("UPDATE emergency_contacts SET name=?,category=?,number=?,province=?,district=?,city=?,coverage=?,source=?,source_url=?,verification_status=?,verification_date=?,demo=?,nationwide=? WHERE id=?", params);
                    logAction(db, s.userId, "EMERGENCY_CONTACT_UPDATED", req.path_params.at("id"));
                    res.set_content("{\"message\":\"Emergency contact updated\"}", "application/json");
                }
            } catch (const std::exception& e) {
                res.status = 400;
                res.set_content(json({{"error",e.what()}}).dump(), "application/json");
            }
        };
        server.Post("/api/contacts", [&](const httplib::Request&r, httplib::Response&x){ emergencyContactCrud(r,x,"POST"); });
        server.Put("/api/contacts/:id", [&](const httplib::Request&r, httplib::Response&x){ emergencyContactCrud(r,x,"PUT"); });
        server.Delete("/api/contacts/:id", [&](const httplib::Request&r, httplib::Response&x){ emergencyContactCrud(r,x,"DELETE"); });

        server.Get("/api/locations/provinces", [&db](const httplib::Request&, httplib::Response& res) {
            setJsonHeaders(res);
            res.set_content(db.executeQuery(
                "SELECT id,name FROM provinces ORDER BY name").dump(), "application/json");
        });

        server.Get("/api/locations/districts", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            std::string province = req.has_param("province") ? req.get_param_value("province") : "";
            nlohmann::json rows = province.empty()
                ? db.executeQuery("SELECT d.id,d.name,p.name AS province FROM districts d JOIN provinces p ON p.id=d.province_id ORDER BY p.name,d.name")
                : db.executeQuery("SELECT d.id,d.name FROM districts d JOIN provinces p ON p.id=d.province_id WHERE p.name=? ORDER BY d.name", {province});
            res.set_content(rows.dump(), "application/json");
        });

        server.Get("/api/locations/cities", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            std::string district = req.has_param("district") ? req.get_param_value("district") : "";
            nlohmann::json rows = district.empty()
                ? db.executeQuery("SELECT c.id,c.name,d.name AS district,p.name AS province FROM cities c JOIN districts d ON d.id=c.district_id JOIN provinces p ON p.id=d.province_id ORDER BY p.name,d.name,c.name")
                : db.executeQuery("SELECT c.id,c.name FROM cities c JOIN districts d ON d.id=c.district_id WHERE d.name=? ORDER BY c.name", {district});
            res.set_content(rows.dump(), "application/json");
        });

        server.Get("/api/specializations", [&db](const httplib::Request&, httplib::Response& res) {
            setJsonHeaders(res);
            res.set_content(db.executeQuery(
                "SELECT id,name FROM medical_specializations ORDER BY name").dump(), "application/json");
        });

        server.Post("/api/register", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            try {
                auto body = json::parse(req.body);
                std::string name = body.value("name","");
                std::string email = body.value("email","");
                std::string password = body.value("password","");
                std::string phone = body.value("phone","");
                std::string city = body.value("city","");
                std::string address = body.value("address","");
                if (name.empty() || email.empty() || password.empty() ||
                    phone.empty() || city.empty() || address.empty())
                    throw std::invalid_argument("All registration fields are required");
                if (password.size() < 8) throw std::invalid_argument("Password must be at least 8 characters");
                if (!db.execute("INSERT INTO users(name,email,password_hash,phone,city,district,province,address,role) VALUES(?,?,?,?,?,?,?,?,?)",
                    {name,email,createPasswordHash(password),phone,city,body.value("district",""),
                     body.value("province",""),address,"patient"}))
                    throw std::runtime_error("Email is already registered");
                auto rows = db.executeQuery("SELECT id,name,role FROM users WHERE email=?", {email});
                int id = rows.empty() ? 0 : rows[0].value("id",0);
                logAction(db,id,"USER_REGISTERED",email);
                res.status=201;
                res.set_content(json({{"message","Registration successful"}}).dump(),"application/json");
            } catch (const std::exception& e) {
                res.status=400;
                res.set_content(json({{"error",e.what()}}).dump(),"application/json");
            }
        });

        server.Post("/api/login", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            try {
                auto body=json::parse(req.body);
                std::string email=body.value("email","");
                std::string password=body.value("password","");
                auto rows=db.executeQuery(
                    "SELECT id,name,email,password_hash,role FROM users WHERE email=?",{email});
                if(rows.empty() || !verifyPassword(password,rows[0].value("password_hash","")))
                    throw std::invalid_argument("Invalid email or password");
                std::string token=randomToken();
                Session session{rows[0].value("id",0),rows[0].value("role",""),rows[0].value("name",""),
                                std::chrono::steady_clock::now()+sessionLifetime};
                {
                    std::lock_guard<std::mutex> lock(sessionsMutex);
                    sessions[token]=session;
                }
                logAction(db,session.userId,"USER_LOGIN",email);
                res.set_content(json({{"token",token},{"user",
                    {{"id",session.userId},{"name",session.name},{"role",session.role},{"email",email}}}}).dump(),
                    "application/json");
            } catch(const std::exception& e) {
                res.status=401;
                res.set_content(json({{"error",e.what()}}).dump(),"application/json");
            }
        });

        server.Post("/api/logout", [](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            std::string token;
            if (req.has_header("Authorization")) {
                token=req.get_header_value("Authorization");
                if (token.rfind("Bearer ",0)==0) token=token.substr(7);
            } else if (req.has_header("X-Session-Token")) {
                token=req.get_header_value("X-Session-Token");
            }
            {
                std::lock_guard<std::mutex> lock(sessionsMutex);
                sessions.erase(token);
            }
            res.set_content(json({{"message","Logged out"}}).dump(),"application/json");
        });

        server.Get("/api/me", [](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res); Session session;
            if(!authorized(req,"",session))
                {res.status=401; res.set_content("{\"error\":\"Authentication required\"}","application/json"); return;}
            res.set_content(json({{"id",session.userId},{"name",session.name},{"role",session.role}}).dump(),"application/json");
        });

        server.Put("/api/me", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res); Session s;
            if (!authorized(req,"",s)) {
                res.status=401; res.set_content("{\"error\":\"Authentication required\"}","application/json"); return;
            }
            try {
                auto b=json::parse(req.body);
                std::string name=b.value("name",""),phone=b.value("phone",""),
                            city=b.value("city",""),address=b.value("address","");
                if(name.empty()||phone.empty()||city.empty()||address.empty())
                    throw std::invalid_argument("Name, phone, city and address are required");
                if(!db.execute("UPDATE users SET name=?,phone=?,city=?,address=? WHERE id=?",
                               {name,phone,city,address,std::to_string(s.userId)}))
                    throw std::runtime_error("Profile could not be updated");
                res.set_content("{\"message\":\"Profile updated\"}","application/json");
            } catch(const std::exception& e) {
                res.status=400; res.set_content(json({{"error",e.what()}}).dump(),"application/json");
            }
        });

        server.Get("/api/hospitals", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            std::string name=req.has_param("name")?req.get_param_value("name"):"";
            std::string city=req.has_param("city")?req.get_param_value("city"):"";
            std::string province=req.has_param("province")?req.get_param_value("province"):"";
            std::string district=req.has_param("district")?req.get_param_value("district"):"";
            std::string category=req.has_param("category")?req.get_param_value("category"):"";
            std::string services=req.has_param("services")?req.get_param_value("services"):"";
            std::string sql="SELECT * FROM hospitals WHERE 1=1";
            std::vector<std::string> params;
            if(!name.empty()){sql+=" AND name LIKE ?"; params.push_back("%"+name+"%");}
            if(!city.empty()){sql+=" AND city LIKE ?"; params.push_back("%"+city+"%");}
            if(!province.empty()){sql+=" AND province LIKE ?"; params.push_back("%"+province+"%");}
            if(!district.empty()){sql+=" AND district LIKE ?"; params.push_back("%"+district+"%");}
            if(!category.empty()){sql+=" AND category LIKE ?"; params.push_back("%"+category+"%");}
            if(!services.empty()){sql+=" AND (services LIKE ? OR departments LIKE ?)"; params.push_back("%"+services+"%"); params.push_back("%"+services+"%");}
            sql+=" ORDER BY name";
            res.set_content(db.executeQuery(sql,params).dump(),"application/json");
        });

        server.Get("/api/hospitals/:id", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            auto rows = db.executeQuery("SELECT * FROM hospitals WHERE id=?",
                                        {req.path_params.at("id")});
            if (rows.empty()) {
                res.status = 404;
                res.set_content("{\"error\":\"Hospital not found\"}","application/json");
                return;
            }
            res.set_content(rows[0].dump(),"application/json");
        });

        server.Post("/api/hospitals", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res); Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            try{auto b=json::parse(req.body);
                std::string name=b.value("name",""),city=b.value("city",""),address=b.value("address",""),
                            phone=b.value("phone",""),services=b.value("services","");
                Hospital h(0,name,city,address,phone,services,false);
                if(!db.execute("INSERT INTO hospitals(name,city,district,province,address,phone,services,category,departments,website,emergency_department,source_url,verification_status,verification_date,verified) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,0)",
                    {h.name(),h.city(),b.value("district",""),b.value("province",""),h.address(),h.phone(),h.services(),
                     b.value("category","Public medical facility"),b.value("departments",""),b.value("website",""),
                     b.value("emergency_department",false)?"1":"0",b.value("source_url",""),
                     b.value("verification_status","Unverified"),b.value("verification_date","")}))
                    throw std::runtime_error("Could not add hospital");
                logAction(db,s.userId,"HOSPITAL_CREATED",name);
                res.status=201;res.set_content("{\"message\":\"Hospital added\"}","application/json");
            }catch(const std::exception&e){res.status=400;res.set_content(json({{"error",e.what()}}).dump(),"application/json");}
        });

        server.Put("/api/hospitals/:id", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res); Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            try{auto b=json::parse(req.body);
                if(!db.execute("UPDATE hospitals SET name=?,city=?,district=?,province=?,address=?,phone=?,services=?,category=?,departments=?,website=?,emergency_department=?,source_url=?,verification_status=?,verification_date=? WHERE id=?",
                    {b.value("name",""),b.value("city",""),b.value("district",""),b.value("province",""),
                     b.value("address",""),b.value("phone",""),b.value("services",""),
                     b.value("category","Public medical facility"),b.value("departments",""),b.value("website",""),
                     b.value("emergency_department",false)?"1":"0",b.value("source_url",""),
                     b.value("verification_status","Unverified"),b.value("verification_date",""),req.path_params.at("id")}))
                    throw std::runtime_error("Hospital not found");
                logAction(db,s.userId,"HOSPITAL_UPDATED",req.path_params.at("id"));
                res.set_content("{\"message\":\"Hospital updated\"}","application/json");
            }catch(const std::exception&e){res.status=400;res.set_content(json({{"error",e.what()}}).dump(),"application/json");}
        });

        server.Delete("/api/hospitals/:id", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res); Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            db.execute("DELETE FROM hospitals WHERE id=?",{req.path_params.at("id")});
            logAction(db,s.userId,"HOSPITAL_DELETED",req.path_params.at("id"));
            res.set_content("{\"message\":\"Hospital deleted\"}","application/json");
        });

        server.Get("/api/doctors", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            std::string name=req.has_param("name")?req.get_param_value("name"):"";
            std::string city=req.has_param("city")?req.get_param_value("city"):"";
            std::string specialization=req.has_param("specialization")?req.get_param_value("specialization"):"";
            std::string province=req.has_param("province")?req.get_param_value("province"):"";
            std::string district=req.has_param("district")?req.get_param_value("district"):"";
            std::string hospital=req.has_param("hospital")?req.get_param_value("hospital"):"";
            std::string sql="SELECT * FROM doctors WHERE 1=1"; std::vector<std::string> p;
            if(!name.empty()){sql+=" AND name LIKE ?";p.push_back("%"+name+"%");}
            if(!city.empty()){sql+=" AND city LIKE ?";p.push_back("%"+city+"%");}
            if(!specialization.empty()){sql+=" AND specialization LIKE ?";p.push_back("%"+specialization+"%");}
            if(!province.empty()){sql+=" AND province LIKE ?";p.push_back("%"+province+"%");}
            if(!district.empty()){sql+=" AND district LIKE ?";p.push_back("%"+district+"%");}
            if(!hospital.empty()){sql+=" AND hospital_affiliation LIKE ?";p.push_back("%"+hospital+"%");}
            sql+=" ORDER BY name";
            res.set_content(db.executeQuery(sql,p).dump(),"application/json");
        });

        server.Get("/api/doctors/:id", [&db](const httplib::Request& req, httplib::Response& res) {
            setJsonHeaders(res);
            auto rows = db.executeQuery("SELECT * FROM doctors WHERE id=?",
                                        {req.path_params.at("id")});
            if (rows.empty()) {
                res.status = 404;
                res.set_content("{\"error\":\"Doctor not found\"}","application/json");
                return;
            }
            res.set_content(rows[0].dump(),"application/json");
        });

        auto doctorCrud = [&db](const httplib::Request& req, httplib::Response& res, const std::string& method) {
            setJsonHeaders(res); Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            if(method=="POST"){auto b=json::parse(req.body);
                db.execute("INSERT INTO doctors(name,specialization,hospital_affiliation,city,district,province,contact,qualifications,appointment_info,source_url,verification_status,verification_date) VALUES(?,?,?,?,?,?,?,?,?,?,?,?)",
                    {b.value("name",""),b.value("specialization",""),b.value("hospital_affiliation",""),
                     b.value("city",""),b.value("district",""),b.value("province",""),b.value("contact",""),
                     b.value("qualifications",""),b.value("appointment_info",""),b.value("source_url",""),
                     b.value("verification_status","Unverified"),b.value("verification_date","")});
                logAction(db,s.userId,"DOCTOR_CREATED",b.value("name",""));
                res.status=201;res.set_content("{\"message\":\"Doctor added\"}","application/json");
            }else if(method=="PUT"){auto b=json::parse(req.body);
                db.execute("UPDATE doctors SET name=?,specialization=?,hospital_affiliation=?,city=?,district=?,province=?,contact=?,qualifications=?,appointment_info=?,source_url=?,verification_status=?,verification_date=? WHERE id=?",
                    {b.value("name",""),b.value("specialization",""),b.value("hospital_affiliation",""),
                     b.value("city",""),b.value("district",""),b.value("province",""),b.value("contact",""),
                     b.value("qualifications",""),b.value("appointment_info",""),b.value("source_url",""),
                     b.value("verification_status","Unverified"),b.value("verification_date",""),req.path_params.at("id")});
                res.set_content("{\"message\":\"Doctor updated\"}","application/json");
            }else{db.execute("DELETE FROM doctors WHERE id=?",{req.path_params.at("id")});
                res.set_content("{\"message\":\"Doctor deleted\"}","application/json");}
        };
        server.Post("/api/doctors",[&](const httplib::Request&r,httplib::Response&x){doctorCrud(r,x,"POST");});
        server.Put("/api/doctors/:id",[&](const httplib::Request&r,httplib::Response&x){doctorCrud(r,x,"PUT");});
        server.Delete("/api/doctors/:id",[&](const httplib::Request&r,httplib::Response&x){doctorCrud(r,x,"DELETE");});

        server.Get("/api/donors",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res);
            std::string blood=req.has_param("blood_group")?req.get_param_value("blood_group"):"";
            std::string city=req.has_param("city")?req.get_param_value("city"):"";
            std::string province=req.has_param("province")?req.get_param_value("province"):"";
            std::string district=req.has_param("district")?req.get_param_value("district"):"";
            std::string sql="SELECT id,name,blood_group,city,location,CASE WHEN consent=1 THEN contact ELSE '' END AS contact,consent,availability FROM blood_donors WHERE 1=1";
            std::vector<std::string>p;
            if(!blood.empty()){sql+=" AND blood_group=?";p.push_back(blood);}
            if(!city.empty()){sql+=" AND city LIKE ?";p.push_back("%"+city+"%");}
            if(!province.empty()){sql+=" AND province LIKE ?";p.push_back("%"+province+"%");}
            if(!district.empty()){sql+=" AND district LIKE ?";p.push_back("%"+district+"%");}
            sql+=" ORDER BY name";
            res.set_content(db.executeQuery(sql,p).dump(),"application/json");
        });

        auto donorCrud=[&db](const httplib::Request&req,httplib::Response&res,const std::string&method){
            setJsonHeaders(res); Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            try{
                if(method=="DELETE"){
                    db.execute("DELETE FROM blood_donors WHERE id=?",{req.path_params.at("id")});
                    logAction(db,s.userId,"DONOR_DELETED",req.path_params.at("id"));
                    res.set_content("{\"message\":\"Donor record deleted\"}","application/json");
                    return;
                }
                auto b=json::parse(req.body);
                bool consent=b.value("consent",false);
                std::string availability=b.value("availability","Unconfirmed");
                if(method=="POST"){
                    BloodDonor d(0,b.value("name",""),b.value("blood_group",""),b.value("city",""),b.value("location",""),b.value("contact",""),consent,availability);
                    db.execute("INSERT INTO blood_donors(name,blood_group,city,district,province,location,contact,consent,availability) VALUES(?,?,?,?,?,?,?,?,?)",
                        {d.name(),d.bloodGroup(),d.city(),b.value("district",""),b.value("province",""),d.location(),
                         consent?d.publicContact():b.value("contact",""),consent?"1":"0",d.availability()});
                    logAction(db,s.userId,"DONOR_CREATED",d.name());
                    res.status=201;res.set_content("{\"message\":\"Donor record added\"}","application/json");
                }else{
                    db.execute("UPDATE blood_donors SET name=?,blood_group=?,city=?,district=?,province=?,location=?,contact=?,consent=?,availability=? WHERE id=?",
                        {b.value("name",""),b.value("blood_group",""),b.value("city",""),b.value("district",""),b.value("province",""),
                         b.value("location",""),b.value("contact",""),consent?"1":"0",availability,req.path_params.at("id")});
                    res.set_content("{\"message\":\"Donor record updated\"}","application/json");
                }
            }catch(const std::exception&e){res.status=400;res.set_content(json({{"error",e.what()}}).dump(),"application/json");}
        };
        server.Post("/api/donors",[&](const httplib::Request&r,httplib::Response&x){donorCrud(r,x,"POST");});
        server.Put("/api/donors/:id",[&](const httplib::Request&r,httplib::Response&x){donorCrud(r,x,"PUT");});
        server.Delete("/api/donors/:id",[&](const httplib::Request&r,httplib::Response&x){donorCrud(r,x,"DELETE");});
        server.Post("/api/donors/register",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res); Session s;
            if(!authorized(req,"",s)){res.status=401;res.set_content("{\"error\":\"Authentication required\"}","application/json");return;}
            try{auto b=json::parse(req.body);
                bool consent=b.value("consent",false);
                BloodDonor d(0,b.value("name",""),b.value("blood_group",""),b.value("city",""),b.value("location",""),b.value("contact",""),consent,"Unconfirmed");
                db.execute("INSERT INTO blood_donors(name,blood_group,city,district,province,location,contact,consent,availability) VALUES(?,?,?,?,?,?,?,?,?)",
                    {d.name(),d.bloodGroup(),d.city(),b.value("district",""),b.value("province",""),d.location(),
                     b.value("contact",""),consent?"1":"0","Unconfirmed"});
                logAction(db,s.userId,"DONOR_REGISTERED",d.bloodGroup()+" - "+d.city());
                res.status=201;res.set_content("{\"message\":\"Donor registration submitted with unconfirmed availability\"}","application/json");
            }catch(const std::exception&e){res.status=400;res.set_content(json({{"error",e.what()}}).dump(),"application/json");}
        });

        server.Get("/api/emergency",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res); Session s;
            if(!authorized(req,"",s)){res.status=401;res.set_content("{\"error\":\"Authentication required\"}","application/json");return;}
            std::string sql="SELECT * FROM emergency_requests";
            std::vector<std::string>p;
            if(s.role!="admin"){sql+=" WHERE user_id=?";p.push_back(std::to_string(s.userId));}
            sql+=" ORDER BY submitted_at DESC";
            res.set_content(db.executeQuery(sql,p).dump(),"application/json");
        });
        server.Post("/api/emergency",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res); Session s;
            if(!authorized(req,"",s)){res.status=401;res.set_content("{\"error\":\"Authentication required\"}","application/json");return;}
            try{auto b=json::parse(req.body);
                std::string name=b.value("name",""),contact=b.value("contact",""),category=b.value("category",""),
                    city=b.value("city",""),location=b.value("location",""),description=b.value("description","");
                if(name.empty()||contact.empty()||category.empty()||city.empty()||location.empty()||description.empty())
                    throw std::invalid_argument("All emergency request fields are required");
                db.execute("INSERT INTO emergency_requests(user_id,name,contact,category,city,district,province,location,description,status) VALUES(?,?,?,?,?,?,?,?,?,?)",
                    {std::to_string(s.userId),name,contact,category,city,b.value("district",""),b.value("province",""),
                     location,description,"Pending"});
                logAction(db,s.userId,"EMERGENCY_SUBMITTED",category+" - "+city);
                res.status=201;res.set_content("{\"message\":\"Emergency request submitted\"}","application/json");
            }catch(const std::exception&e){res.status=400;res.set_content(json({{"error",e.what()}}).dump(),"application/json");}
        });
        server.Put("/api/emergency/:id",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res); Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            auto b=json::parse(req.body);std::string status=b.value("status","Pending");
            if(status!="Pending"&&status!="Under Review"&&status!="Resolved"&&status!="Closed"){res.status=400;res.set_content("{\"error\":\"Invalid status\"}","application/json");return;}
            db.execute("UPDATE emergency_requests SET status=? WHERE id=?",{status,req.path_params.at("id")});
            logAction(db,s.userId,"EMERGENCY_STATUS_UPDATED",req.path_params.at("id")+" "+status);
            res.set_content("{\"message\":\"Status updated\"}","application/json");
        });
        server.Delete("/api/emergency/:id",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res); Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            db.execute("DELETE FROM emergency_requests WHERE id=?",{req.path_params.at("id")});
            logAction(db,s.userId,"EMERGENCY_DELETED",req.path_params.at("id"));
            res.set_content("{\"message\":\"Emergency request deleted\"}","application/json");
        });

        server.Get("/api/admin/stats",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res);Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            json stats={{"users",db.executeQuery("SELECT COUNT(*) AS count FROM users")[0].value("count",0)},
                        {"hospitals",db.executeQuery("SELECT COUNT(*) AS count FROM hospitals")[0].value("count",0)},
                        {"doctors",db.executeQuery("SELECT COUNT(*) AS count FROM doctors")[0].value("count",0)},
                        {"donors",db.executeQuery("SELECT COUNT(*) AS count FROM blood_donors")[0].value("count",0)},
                        {"emergency",db.executeQuery("SELECT COUNT(*) AS count FROM emergency_requests")[0].value("count",0)}};
            res.set_content(stats.dump(),"application/json");
        });
        server.Get("/api/admin/users",[&db](const httplib::Request&req,httplib::Response&res){
            setJsonHeaders(res);Session s;
            if(!authorized(req,"admin",s)){res.status=403;res.set_content("{\"error\":\"Admin access required\"}","application/json");return;}
            res.set_content(db.executeQuery("SELECT id,name,email,phone,city,district,province,address,role FROM users ORDER BY id").dump(),"application/json");
        });

        server.set_mount_point("/", "./frontend");
        std::cout << "PakCare server running at http://localhost:8081\n";
        if (!server.listen("0.0.0.0", 8081)) return 1;
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << "\n";
        return 1;
    }
}
