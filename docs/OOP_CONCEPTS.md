# PakCare OOP Concepts

## Classes and Objects

PakCare uses the C++ classes `User`, `Patient`, `Admin`, `Hospital`, `Doctor`, `BloodDonor`, `EmergencyRequest`, and `DatabaseManager`. Objects represent actual users and records used by the backend.

## Encapsulation

Model fields such as `Hospital::name_` and `BloodDonor::bloodGroup_` are private. Public getter and setter methods control access. `BloodDonor` validates supported blood groups in its constructor.

## Inheritance

`Patient` and `Admin` inherit from `User`. Both derived classes retain shared user fields and behavior from the base class.

## Polymorphism

`User::dashboardTitle()` is virtual and is overridden by `Patient::dashboardTitle()` and `Admin::dashboardTitle()`. This allows different dashboard titles to be selected from a base-class pointer or reference at runtime.

## Constructors

The models provide default and parameterized constructors. Constructors initialize fields and perform meaningful validation for required values and blood groups.

## Function Overloading

Hospital and doctor search behavior supports multiple query parameters. C++ overload patterns are also applied to model constructors where default and parameterized initialization are both needed.

## File Handling

The backend uses `std::ofstream` in `logAction()` to append application activity to `activity.log`. Database backups and exported reports can use the same C++ file streams.

## Exception Handling

Database initialization and API form processing use `try/catch` blocks and meaningful `std::invalid_argument` and `std::runtime_error` exceptions.
