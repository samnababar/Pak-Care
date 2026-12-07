# PakCare Database Design

PakCare uses SQLite and stores records in `backend/database/pakcare.sqlite`.

## Tables

- `users`: patient and administrator accounts
- `hospitals`: hospital name, city, address, phone, services, and verification state
- `doctors`: doctor specialization, affiliation, city, and contact
- `blood_donors`: blood group, location, consent state, and availability
- `emergency_requests`: submitted assistance requests and status
- `activity_logs`: account and administration activity

## Security

- Passwords are stored as PBKDF2-SHA256 hashes with random salts.
- SQL input is bound using prepared SQLite statements.
- The `users.role` field is constrained to `patient` or `admin`.
- Blood donor contact values are hidden in public query responses unless consent is recorded.
