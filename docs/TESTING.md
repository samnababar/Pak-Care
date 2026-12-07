# PakCare Testing and Acceptance

## Build verification

The C++17 backend builds successfully with CMake, Ninja, GCC, and SQLite amalgamation.

```powershell
cmake -S backend -B backend/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build backend/build
```

## Local run

```powershell
.\backend\build\pakcare_server.exe
```

Open `http://localhost:8081`.

## API acceptance checks

Verified locally:

- Homepage and static frontend delivery
- Demo hospital, doctor and blood donor records
- Public hospital, doctor, donor, and emergency contact APIs
- Patient registration
- Patient login and logout
- Administrator login
- Authentication-required endpoints
- Administrator role protection
- Hospital create, search, update, and delete
- Doctor create, search, update, and delete
- Blood donor create, search, update, and delete
- Voluntary donor registration
- Donor contact consent behavior
- Emergency request create, search, status update, and delete
- SQLite persistence after server restart

## Deployment remainder

Deployment was not claimed until HTTPS hosting for a C++ backend is configured and live. The local server is the tested presentation environment.
