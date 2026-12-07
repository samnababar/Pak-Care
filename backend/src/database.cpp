#include "database.hpp"
#include <stdexcept>
#include <cstring>

namespace pakcare {

DatabaseManager::DatabaseManager(std::string path) : path_(std::move(path)) {
    if (sqlite3_open(path_.c_str(), &db_) != SQLITE_OK) {
        throw std::runtime_error(lastError());
    }
    sqlite3_busy_timeout(db_, 5000);
}

DatabaseManager::~DatabaseManager() {
    if (db_) sqlite3_close(db_);
}

std::string DatabaseManager::lastError() const {
    return db_ ? sqlite3_errmsg(db_) : "Database is not open";
}

sqlite3_int64 DatabaseManager::changes() const {
    return db_ ? sqlite3_changes(db_) : 0;
}

bool DatabaseManager::execute(const std::string& sql,
                              const std::vector<std::string>& params) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) return false;
    for (size_t i = 0; i < params.size(); ++i) {
        if (sqlite3_bind_text(stmt, static_cast<int>(i + 1),
                              params[i].c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK) {
            sqlite3_finalize(stmt);
            return false;
        }
    }
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return false;
    }
    sqlite3_int64 changes = sqlite3_changes(db_);
    sqlite3_finalize(stmt);
    return changes >= 0;
}

nlohmann::json DatabaseManager::executeQuery(const std::string& sql,
                                              const std::vector<std::string>& params) {
    sqlite3_stmt* stmt = nullptr;
    nlohmann::json result = nlohmann::json::array();
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(lastError());
    }
    for (size_t i = 0; i < params.size(); ++i) {
        if (sqlite3_bind_text(stmt, static_cast<int>(i + 1),
                              params[i].c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK) {
            std::string error = lastError();
            sqlite3_finalize(stmt);
            throw std::runtime_error("Database bind failed: " + error);
        }
    }
    int columns = sqlite3_column_count(stmt);
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        nlohmann::json row;
        for (int i = 0; i < columns; ++i) {
            const char* name = sqlite3_column_name(stmt, i);
            int type = sqlite3_column_type(stmt, i);
            if (type == SQLITE_INTEGER) {
                row[name] = sqlite3_column_int64(stmt, i);
            } else if (type == SQLITE_FLOAT) {
                row[name] = sqlite3_column_double(stmt, i);
            } else if (type == SQLITE_TEXT) {
                const unsigned char* text = sqlite3_column_text(stmt, i);
                row[name] = text ? std::string(reinterpret_cast<const char*>(text)) : "";
            } else if (type == SQLITE_NULL) {
                row[name] = nullptr;
            } else {
                const void* blob = sqlite3_column_blob(stmt, i);
                int bytes = sqlite3_column_bytes(stmt, i);
                row[name] = blob ? std::string(static_cast<const char*>(blob), bytes) : "";
            }
        }
        result.push_back(row);
    }
    if (rc != SQLITE_DONE) {
        std::string error = lastError();
        sqlite3_finalize(stmt);
        throw std::runtime_error("Database query failed: " + error);
    }
    sqlite3_finalize(stmt);
    return result;
}

void DatabaseManager::initialize() {
    const char* schema = R"SQL(
PRAGMA foreign_keys = ON;
CREATE TABLE IF NOT EXISTS users (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 name TEXT NOT NULL,
 email TEXT NOT NULL UNIQUE,
 password_hash TEXT NOT NULL,
 phone TEXT NOT NULL,
 city TEXT NOT NULL,
 address TEXT NOT NULL,
 role TEXT NOT NULL CHECK(role IN ('patient','admin'))
);
CREATE TABLE IF NOT EXISTS provinces (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 name TEXT NOT NULL UNIQUE
);
CREATE TABLE IF NOT EXISTS districts (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 province_id INTEGER NOT NULL,
 name TEXT NOT NULL,
 UNIQUE(province_id,name),
 FOREIGN KEY(province_id) REFERENCES provinces(id) ON DELETE CASCADE
);
CREATE TABLE IF NOT EXISTS cities (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 district_id INTEGER NOT NULL,
 name TEXT NOT NULL,
 UNIQUE(district_id,name),
 FOREIGN KEY(district_id) REFERENCES districts(id) ON DELETE CASCADE
);
CREATE TABLE IF NOT EXISTS medical_specializations (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 name TEXT NOT NULL UNIQUE
);
CREATE TABLE IF NOT EXISTS hospitals (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 name TEXT NOT NULL,
 city TEXT NOT NULL,
 address TEXT NOT NULL,
 phone TEXT NOT NULL,
 services TEXT NOT NULL,
 verified INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS doctors (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 name TEXT NOT NULL,
 specialization TEXT NOT NULL,
 hospital_affiliation TEXT NOT NULL,
 city TEXT NOT NULL,
 contact TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS blood_donors (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 name TEXT NOT NULL,
 blood_group TEXT NOT NULL CHECK(blood_group IN ('A+','A-','B+','B-','AB+','AB-','O+','O-')),
 city TEXT NOT NULL,
 location TEXT NOT NULL,
 contact TEXT NOT NULL,
 consent INTEGER NOT NULL DEFAULT 0,
 availability TEXT NOT NULL DEFAULT 'Unconfirmed',
 created_at TEXT NOT NULL DEFAULT (datetime('now'))
);
CREATE TABLE IF NOT EXISTS emergency_requests (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 user_id INTEGER,
 name TEXT NOT NULL,
 contact TEXT NOT NULL,
 category TEXT NOT NULL,
 city TEXT NOT NULL,
 location TEXT NOT NULL,
 description TEXT NOT NULL,
 status TEXT NOT NULL DEFAULT 'Pending',
 submitted_at TEXT NOT NULL DEFAULT (datetime('now')),
 FOREIGN KEY(user_id) REFERENCES users(id) ON DELETE SET NULL
);
CREATE TABLE IF NOT EXISTS emergency_contacts (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 name TEXT NOT NULL,
 category TEXT NOT NULL,
 number TEXT NOT NULL DEFAULT '',
 province TEXT NOT NULL DEFAULT '',
 district TEXT NOT NULL DEFAULT '',
 city TEXT NOT NULL DEFAULT '',
 coverage TEXT NOT NULL DEFAULT '',
 source TEXT NOT NULL DEFAULT '',
 source_url TEXT NOT NULL DEFAULT '',
 verification_status TEXT NOT NULL DEFAULT 'Unverified',
 verification_date TEXT NOT NULL DEFAULT '',
 demo INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS activity_logs (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 user_id INTEGER,
 action TEXT NOT NULL,
 details TEXT,
 created_at TEXT NOT NULL DEFAULT (datetime('now')),
 FOREIGN KEY(user_id) REFERENCES users(id) ON DELETE SET NULL
);
CREATE TABLE IF NOT EXISTS app_meta (
 key TEXT PRIMARY KEY,
 value TEXT NOT NULL
);
)SQL";
    char* error = nullptr;
    if (sqlite3_exec(db_, schema, nullptr, nullptr, &error) != SQLITE_OK) {
        std::string message = error ? error : lastError();
        sqlite3_free(error);
        throw std::runtime_error(message);
    }

    auto ensureColumn = [this](const std::string& table, const std::string& column,
                               const std::string& definition) {
        sqlite3_stmt* stmt = nullptr;
        std::string sql = "PRAGMA table_info(" + table + ")";
        if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            bool exists = false;
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const unsigned char* name = sqlite3_column_text(stmt, 1);
                if (name && column == reinterpret_cast<const char*>(name)) exists = true;
            }
            sqlite3_finalize(stmt);
            if (!exists) execute("ALTER TABLE " + table + " ADD COLUMN " + column + " " + definition);
        }
    };
    ensureColumn("hospitals", "district", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("hospitals", "province", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("hospitals", "category", "TEXT NOT NULL DEFAULT 'Public medical facility'");
    ensureColumn("hospitals", "departments", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("hospitals", "website", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("hospitals", "emergency_department", "INTEGER NOT NULL DEFAULT 0");
    ensureColumn("hospitals", "source_url", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("hospitals", "verification_status", "TEXT NOT NULL DEFAULT 'Unverified'");
    ensureColumn("hospitals", "verification_date", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("hospitals", "demo", "INTEGER NOT NULL DEFAULT 0");
    ensureColumn("doctors", "demo", "INTEGER NOT NULL DEFAULT 0");
    ensureColumn("doctors", "district", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("doctors", "province", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("doctors", "qualifications", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("doctors", "appointment_info", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("doctors", "source_url", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("doctors", "verification_status", "TEXT NOT NULL DEFAULT 'Unverified'");
    ensureColumn("doctors", "verification_date", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("blood_donors", "province", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("blood_donors", "district", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("blood_donors", "demo", "INTEGER NOT NULL DEFAULT 0");
    ensureColumn("emergency_requests", "province", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("emergency_requests", "district", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("emergency_contacts", "nationwide", "INTEGER NOT NULL DEFAULT 0");
    ensureColumn("users", "province", "TEXT NOT NULL DEFAULT ''");
    ensureColumn("users", "district", "TEXT NOT NULL DEFAULT ''");

    auto contactCount = executeQuery("SELECT COUNT(*) AS count FROM emergency_contacts");
    if (!contactCount.empty() && contactCount[0].value("count", 0) == 0) {
        execute("INSERT INTO emergency_contacts(name,category,number,province,district,city,coverage,source,source_url,verification_status,verification_date,demo) VALUES(?,?,?,?,?,?,?,?,?,?,?,0)",
                {"Punjab Emergency Service Rescue 1122","Ambulance & Medical Rescue","1122","Punjab","","","Province-specific rescue and ambulance coverage","Punjab Emergency Service Rescue 1122","https://rescue.gov.pk/","Official source reference","2026-12-06"});
        execute("INSERT INTO emergency_contacts(name,category,number,province,district,city,coverage,source,source_url,verification_status,verification_date,demo) VALUES(?,?,?,?,?,?,?,?,?,?,?,0)",
                {"Edhi Ambulance","Ambulance & Medical Rescue","115","","","","Coverage varies by service area","Edhi Foundation","https://edhi.org/","Official source reference","2026-12-06"});
        execute("INSERT INTO emergency_contacts(name,category,number,province,district,city,coverage,source,source_url,verification_status,verification_date,demo) VALUES(?,?,?,?,?,?,?,?,?,?,?,0)",
                {"Pakistan Red Crescent","Blood Emergency Assistance","1030","","","","Nationwide access information should be confirmed locally","Pakistan Red Crescent Society","https://prcs.org.pk/","Official source reference","2026-12-06"});
    }

    const std::vector<std::string> provinces = {
        "Punjab","Sindh","Khyber Pakhtunkhwa","Balochistan",
        "Islamabad Capital Territory","Gilgit-Baltistan","Azad Jammu and Kashmir"
    };
    for (const auto& province : provinces)
        execute("INSERT OR IGNORE INTO provinces(name) VALUES(?)", {province});

    auto seedDistrictCities = [this](const std::string& province,
                                     const std::vector<std::pair<std::string,std::string>>& entries) {
        auto provinceRows = executeQuery("SELECT id FROM provinces WHERE name=?", {province});
        if (provinceRows.empty()) return;
        std::string provinceId = std::to_string(provinceRows[0].value("id",0));
        for (const auto& entry : entries) {
            execute("INSERT OR IGNORE INTO districts(province_id,name) VALUES(?,?)",
                    {provinceId, entry.first});
            auto districtRows = executeQuery(
                "SELECT id FROM districts WHERE province_id=? AND name=?",
                {provinceId, entry.first});
            if (!districtRows.empty()) {
                std::string districtId = std::to_string(districtRows[0].value("id",0));
                execute("INSERT OR IGNORE INTO cities(district_id,name) VALUES(?,?)",
                        {districtId, entry.second});
            }
        }
    };

    seedDistrictCities("Punjab", {
        {"Lahore","Lahore"},{"Faisalabad","Faisalabad"},{"Rawalpindi","Rawalpindi"},
        {"Gujranwala","Gujranwala"},{"Multan","Multan"},{"Sialkot","Sialkot"},
        {"Bahawalpur","Bahawalpur"},{"Sargodha","Sargodha"},{"Sheikhupura","Sheikhupura"},
        {"Rahim Yar Khan","Rahim Yar Khan"},{"Dera Ghazi Khan","Dera Ghazi Khan"},
        {"Jhang","Jhang"},{"Kasur","Kasur"},{"Gujrat","Gujrat"},{"Mandi Bahauddin","Mandi Bahauddin"},
        {"Sahiwal","Sahiwal"},{"Okara","Okara"},{"Attock","Attock"},{"Chakwal","Chakwal"},
        {"Jhelum","Jhelum"},{"Toba Tek Singh","Toba Tek Singh"},{"Bahawalnagar","Bahawalnagar"},
        {"Khanewal","Khanewal"},{"Vehari","Vehari"},{"Lodhran","Lodhran"},{"Muzaffargarh","Muzaffargarh"},
        {"Layyah","Layyah"},{"Bhakkar","Bhakkar"},{"Mianwali","Mianwali"},{"Pakpattan","Pakpattan"},
        {"Hafizabad","Hafizabad"},{"Narowal","Narowal"},{"Nankana Sahib","Nankana Sahib"},
        {"Chiniot","Chiniot"},{"Khushab","Khushab"},{"Rajanpur","Rajanpur"},{"Murree","Murree"}
        ,{"Wah Cantonment","Wah Cantonment"},{"Taxila","Taxila"},{"Kamoke","Kamoke"},{"Wazirabad","Wazirabad"},
        {"Sambrial","Sambrial"},{"Daska","Daska"},{"Bhalwal","Bhalwal"},{"Kundian","Kundian"},
        {"Haroonabad","Haroonabad"},{"Khanpur","Khanpur"},{"Ahmedpur East","Ahmedpur East"},
        {"Burewala","Burewala"},{"Mailsi","Mailsi"},{"Arifwala","Arifwala"},{"Shorkot","Shorkot"},
        {"Jaranwala","Jaranwala"},{"Tandlianwala","Tandlianwala"},{"Kamalia","Kamalia"},
        {"Chichawatni","Chichawatni"},{"Hasilpur","Hasilpur"},{"Yazman","Yazman"},
        {"Fort Abbas","Fort Abbas"},{"Taunsa","Taunsa"},{"Kot Addu","Kot Addu"},{"Jampur","Jampur"},
        {"Pind Dadan Khan","Pind Dadan Khan"},{"Kharian","Kharian"},{"Sangla Hill","Sangla Hill"},
        {"Shujabad","Shujabad"},{"Muridke","Muridke"},{"Renala Khurd","Renala Khurd"}
    });
    seedDistrictCities("Sindh", {
        {"Karachi","Karachi"},{"Hyderabad","Hyderabad"},{"Sukkur","Sukkur"},
        {"Larkana","Larkana"},{"Nawabshah","Nawabshah"},{"Mirpur Khas","Mirpur Khas"},
        {"Jacobabad","Jacobabad"},{"Shikarpur","Shikarpur"},{"Khairpur","Khairpur"},
        {"Tando Allahyar","Tando Allahyar"},{"Badin","Badin"},{"Thatta","Thatta"},
        {"Sanghar","Sanghar"},{"Dadu","Dadu"},{"Jamshoro","Jamshoro"},
        {"Tando Muhammad Khan","Tando Muhammad Khan"},{"Naushahro Feroze","Naushahro Feroze"},
        {"Shaheed Benazirabad","Shaheed Benazirabad"},{"Umerkot","Umerkot"},{"Tharparkar","Tharparkar"},
        {"Qambar Shahdadkot","Qambar Shahdadkot"},{"Matiari","Matiari"},{"Kashmore","Kashmore"},
        {"Ghotki","Ghotki"},{"Sujawal","Sujawal"},{"Malir","Malir"}
        ,{"Shahdadpur","Shahdadpur"},{"Kotri","Kotri"},{"Hala","Hala"},{"Mehrabpur","Mehrabpur"},
        {"Moro","Moro"},{"Sakrand","Sakrand"},{"Ranipur","Ranipur"},{"Islamkot","Islamkot"},
        {"Mithi","Mithi"},{"Diplo","Diplo"},{"Mirpur Bathoro","Mirpur Bathoro"},
        {"Golarchi","Golarchi"},{"Shahdadkot","Shahdadkot"},{"Garhi Khairo","Garhi Khairo"},
        {"Rohri","Rohri"},{"Pano Aqil","Pano Aqil"},{"Gambat","Gambat"},
        {"Kandhkot","Kandhkot"},{"Thul","Thul"},{"Mithiani","Mithiani"},
        {"Kunri","Kunri"},{"Digri","Digri"},{"Samaro","Samaro"},{"Khairpur Nathan Shah","Khairpur Nathan Shah"},
        {"Sehwan","Sehwan"},{"Mehar","Mehar"},{"Johi","Johi"},{"Warah","Warah"},{"Sanghar","Sanghar"},
        {"Khipro","Khipro"},{"Shahpur Chakar","Shahpur Chakar"}
    });
    seedDistrictCities("Khyber Pakhtunkhwa", {
        {"Peshawar","Peshawar"},{"Mardan","Mardan"},{"Abbottabad","Abbottabad"},
        {"Swabi","Swabi"},{"Kohat","Kohat"},{"Dera Ismail Khan","Dera Ismail Khan"},
        {"Bannu","Bannu"},{"Charsadda","Charsadda"},{"Mansehra","Mansehra"},
        {"Nowshera","Nowshera"},{"Swat","Saidu Sharif"},{"Buner","Daggar"},
        {"Lower Dir","Timergara"},{"Upper Dir","Dir"},{"Haripur","Haripur"},
        {"Chitral","Chitral"},{"Hangu","Hangu"},{"Karak","Karak"},{"Lakki Marwat","Lakki Marwat"},
        {"Malakand","Batkhela"},{"Shangla","Alpurai"},{"Torghar","Judba"},{"Kurram","Parachinar"},
        {"Orakzai","Kalaya"},{"North Waziristan","Miranshah"},{"South Waziristan","Wana"},
        {"Bajaur","Khar"},{"Mohmand","Ghalanai"}
        ,{"Timergara","Timergara"},{"Balambat","Balambat"},{"Dargai","Dargai"},
        {"Thana","Thana"},{"Takht Bhai","Takht Bhai"},{"Katlang","Katlang"},
        {"Landi Kotal","Landi Kotal"},{"Jamrud","Jamrud"},{"Tangi","Tangi"},
        {"Shabqadar","Shabqadar"},{"Topi","Topi"},{"Gadoon Amazai","Gadoon Amazai"},
        {"Ghazi","Ghazi"},{"Ayubia","Ayubia"},{"Kaghan","Kaghan"},{"Besham","Besham"},
        {"Alai","Alai"},{"Mansehra","Mansehra"},{"Akora Khattak","Akora Khattak"},
        {"Daraban","Daraban"},{"Dera Adam Khel","Dera Adam Khel"},
        {"Tank","Tank"},{"Kulachi","Kulachi"},{"Mir Ali","Mir Ali"},{"Razmak","Razmak"}
    });
    seedDistrictCities("Balochistan", {
        {"Quetta","Quetta"},{"Gwadar","Gwadar"},{"Turbat","Turbat"},{"Khuzdar","Khuzdar"},
        {"Zhob","Zhob"},{"Chaman","Chaman"},{"Sibi","Sibi"},{"Loralai","Loralai"},
        {"Pishin","Pishin"},{"Kech","Turbat"},{"Lasbela","Uthal"},{"Killa Abdullah","Chaman"},
        {"Dera Bugti","Dera Bugti"},{"Jafarabad","Dera Allahyar"},{"Jhal Magsi","Gandawa"},
        {"Barkhan","Barkhan"},{"Harnai","Harnai"},{"Killa Saifullah","Killa Saifullah"},
        {"Kohlu","Kohlu"},{"Mastung","Mastung"},{"Musakhel","Musakhel"},{"Nushki","Nushki"},
        {"Panjgur","Panjgur"},{"Sherani","Sherani"},{"Washuk","Washuk"},{"Ziarat","Ziarat"},
        {"Awaran","Awaran"},{"Kharan","Kharan"}
        ,{"Hub","Hub"},{"Surab","Surab"},{"Bela","Bela"},{"Ornach","Ornach"},
        {"Wadh","Wadh"},{"Chaghai","Chaghai"},{"Dalbandin","Dalbandin"},
        {"Taftan","Taftan"},{"Nok Kundi","Nok Kundi"},{"Pasni","Pasni"},
        {"Ormara","Ormara"},{"Jewani","Jewani"},{"Kalat","Kalat"},
        {"Mach","Mach"},{"Dhadar","Dhadar"}
    });
    seedDistrictCities("Islamabad Capital Territory", {{"Islamabad","Islamabad"}});
    seedDistrictCities("Gilgit-Baltistan", {
        {"Gilgit","Gilgit"},{"Skardu","Skardu"},{"Hunza","Aliabad"},{"Nagar","Nagar"},
        {"Ghanche","Khaplu"},{"Ghizer","Gahkuch"},{"Shigar","Shigar"},{"Astore","Astore"},
        {"Diamer","Chilas"},{"Kharmang","Kharmang"}
    });
    seedDistrictCities("Azad Jammu and Kashmir", {
        {"Muzaffarabad","Muzaffarabad"},{"Mirpur","Mirpur"},{"Kotli","Kotli"},
        {"Bhimber","Bhimber"},{"Poonch","Rawalakot"},{"Bagh","Bagh"},
        {"Sudhnuti","Pallandri"},{"Haveli","Forward Kahuta"},{"Neelum","Athmuqam"},
        {"Jhelum Valley","Hattian Bala"}
    });

    const std::vector<std::string> specializations = {
        "General Physician","Cardiologist","Neurologist","Neurosurgeon","Dermatologist",
        "Pediatrician","Gynecologist","Obstetrician","Orthopedic Surgeon","General Surgeon",
        "ENT Specialist","Ophthalmologist","Psychiatrist","Psychologist","Urologist",
        "Nephrologist","Gastroenterologist","Pulmonologist","Endocrinologist","Oncologist",
        "Radiologist","Dentist","Physiotherapist","Anesthesiologist","Dermatologic Surgeon",
        "Infectious Disease Specialist","Emergency Medicine Specialist","Family Medicine Specialist"
    };
    for (const auto& specialization : specializations)
        execute("INSERT OR IGNORE INTO medical_specializations(name) VALUES(?)", {specialization});

    execute("UPDATE hospitals SET demo=1,verified=0,verification_status='Unverified' WHERE name LIKE 'Demo %'");
    execute("UPDATE doctors SET demo=1,verification_status='Unverified' WHERE name LIKE 'Dr. Demo %'");
    execute("UPDATE blood_donors SET demo=1,availability='Demo - Unconfirmed',consent=0,contact='' WHERE name LIKE 'Demo Donor %'");

    auto demoSeed = executeQuery("SELECT value FROM app_meta WHERE key='demo_seed_v1'");
    bool seedDemos = demoSeed.empty();
    if (seedDemos) {

    execute("INSERT INTO hospitals(name,city,district,province,address,phone,services,category,departments,verified,demo,verification_status) "
            "SELECT 'Demo Pakistan Care Hospital','Lahore','Lahore','Punjab','Demo Address - University District','',"
            "'Emergency medicine, diagnostics and general care','Public medical facility','Emergency medicine',0,1,'Unverified'"
            " WHERE NOT EXISTS (SELECT 1 FROM hospitals WHERE name='Demo Pakistan Care Hospital')");
    execute("INSERT INTO hospitals(name,city,district,province,address,phone,services,category,departments,verified,demo,verification_status) "
            "SELECT 'Demo Islamabad Medical Centre','Islamabad','Islamabad','Islamabad Capital Territory','Demo Address - Central District','',"
            "'Cardiology, surgery and outpatient care','Public medical facility','Cardiology',0,1,'Unverified'"
            " WHERE NOT EXISTS (SELECT 1 FROM hospitals WHERE name='Demo Islamabad Medical Centre')");
    execute("INSERT INTO hospitals(name,city,district,province,address,phone,services,category,departments,verified,demo,verification_status) "
            "SELECT 'Demo Karachi Health Complex','Karachi','Karachi','Sindh','Demo Address - Coastal District','',"
            "'Pediatrics, emergency and laboratory services','Public medical facility','Pediatrics',0,1,'Unverified'"
            " WHERE NOT EXISTS (SELECT 1 FROM hospitals WHERE name='Demo Karachi Health Complex')");

    execute("INSERT INTO doctors(name,specialization,hospital_affiliation,city,district,province,contact,verification_status,demo) "
            "SELECT 'Dr. Demo Ayesha Khan','General Physician','Demo Pakistan Care Hospital','Lahore','Lahore','Punjab','Demo listing - contact through the hospital','Unverified',1"
            " WHERE NOT EXISTS (SELECT 1 FROM doctors WHERE name='Dr. Demo Ayesha Khan')");
    execute("INSERT INTO doctors(name,specialization,hospital_affiliation,city,district,province,contact,verification_status,demo) "
            "SELECT 'Dr. Demo Hamza Ali','Cardiologist','Demo Islamabad Medical Centre','Islamabad','Islamabad','Islamabad Capital Territory','Demo listing - contact through the hospital','Unverified',1"
            " WHERE NOT EXISTS (SELECT 1 FROM doctors WHERE name='Dr. Demo Hamza Ali')");
    execute("INSERT INTO doctors(name,specialization,hospital_affiliation,city,district,province,contact,verification_status,demo) "
            "SELECT 'Dr. Demo Sana Tariq','Pediatrician','Demo Karachi Health Complex','Karachi','Karachi','Sindh','Demo listing - contact through the hospital','Unverified',1"
            " WHERE NOT EXISTS (SELECT 1 FROM doctors WHERE name='Dr. Demo Sana Tariq')");

    if (executeQuery("SELECT COUNT(*) AS count FROM blood_donors WHERE name LIKE 'Demo Donor %'")[0].value("count", 0) < 3) {
        execute(
            "INSERT INTO blood_donors(name,blood_group,city,location,contact,consent,availability) "
            "SELECT ?,?,?,?,?,0,'Demo - Unconfirmed' WHERE NOT EXISTS (SELECT 1 FROM blood_donors WHERE name='Demo Donor A')",
            {"Demo Donor A","A+","Lahore","Demo University Area",""});
        execute(
            "INSERT INTO blood_donors(name,blood_group,city,location,contact,consent,availability) "
            "SELECT ?,?,?,?,?,0,'Demo - Unconfirmed' WHERE NOT EXISTS (SELECT 1 FROM blood_donors WHERE name='Demo Donor B')",
            {"Demo Donor B","O-","Islamabad","Demo Central Area",""});
        execute(
            "INSERT INTO blood_donors(name,blood_group,city,location,contact,consent,availability) "
            "SELECT ?,?,?,?,?,0,'Demo - Unconfirmed' WHERE NOT EXISTS (SELECT 1 FROM blood_donors WHERE name='Demo Donor C')",
            {"Demo Donor C","B+","Karachi","Demo Coastal Area",""});
    }
    execute("INSERT OR REPLACE INTO app_meta(key,value) VALUES('demo_seed_v1','seeded')");
    }
}

} // namespace pakcare
