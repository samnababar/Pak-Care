# PakCare

PakCare is a responsive health and emergency assistance website for Pakistan. It uses a C++17 REST backend, SQLite persistence, and an HTML/CSS/JavaScript frontend.

## Run locally

```powershell
cmake -S backend -B backend/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build backend/build
.\backend\build\pakcare_server.exe
```

Open `http://localhost:8081`.

## Initial administrator

Set an environment variable before the first startup:

```powershell
$env:PAKCARE_ADMIN_PASSWORD="Use-A-Strong-Unique-Password"
.\backend\build\pakcare_server.exe
```

The initial administrator email is `admin@pakcare.pk`. The configured password is never written to source code or committed documentation.

## Main features

- Patient registration and login
- Hospital, doctor, and blood donor search
- Voluntary blood donor registration
- Emergency request submission and status tracking
- Separate administrator dashboard
- Hospital, doctor, donor, and emergency request management
- Persistent SQLite storage
- Password hashing with PBKDF2-SHA256 and per-password salts

## Database

The SQLite database is created automatically at:

`backend/database/pakcare.sqlite`

## Verification status

The application is suitable for a local university demonstration. Production deployment requires a C++-hosting provider, HTTPS, a secret-based administrator setup, official emergency-number review, and a database backup strategy.
