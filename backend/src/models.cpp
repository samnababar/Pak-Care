#include "models.hpp"
#include <algorithm>
#include <stdexcept>

namespace pakcare {

static void requireText(const std::string& value, const std::string& field) {
    if (value.empty()) throw std::invalid_argument(field + " is required");
}

User::User(int id, std::string name, std::string email, std::string phone,
           std::string city, std::string address, std::string role)
    : id_(id), name_(std::move(name)), email_(std::move(email)),
      phone_(std::move(phone)), city_(std::move(city)),
      address_(std::move(address)), role_(std::move(role)) {
    requireText(name_, "Name");
    requireText(email_, "Email");
}

int User::id() const { return id_; }
const std::string& User::name() const { return name_; }
const std::string& User::email() const { return email_; }
const std::string& User::role() const { return role_; }
const std::string& User::phone() const { return phone_; }
const std::string& User::city() const { return city_; }
const std::string& User::address() const { return address_; }

void User::setName(const std::string& name) {
    requireText(name, "Name"); name_ = name;
}
void User::setEmail(const std::string& email) {
    requireText(email, "Email"); email_ = email;
}
void User::setPhone(const std::string& phone) { phone_ = phone; }
void User::setCity(const std::string& city) { city_ = city; }
void User::setAddress(const std::string& address) { address_ = address; }
std::string User::dashboardTitle() const { return "User Dashboard"; }

Patient::Patient() : User() { role_ = "patient"; }
Patient::Patient(int id, std::string name, std::string email, std::string phone,
                 std::string city, std::string address)
    : User(id, std::move(name), std::move(email), std::move(phone),
           std::move(city), std::move(address), "patient") {}
std::string Patient::dashboardTitle() const { return "Patient Dashboard"; }

Admin::Admin() : User() { role_ = "admin"; }
Admin::Admin(int id, std::string name, std::string email, std::string phone,
             std::string city, std::string address)
    : User(id, std::move(name), std::move(email), std::move(phone),
           std::move(city), std::move(address), "admin") {}
std::string Admin::dashboardTitle() const { return "Administrator Dashboard"; }

Hospital::Hospital(int id, std::string name, std::string city, std::string address,
                   std::string phone, std::string services, bool verified)
    : id_(id), name_(std::move(name)), city_(std::move(city)),
      address_(std::move(address)), phone_(std::move(phone)),
      services_(std::move(services)), verified_(verified) {
    requireText(name_, "Hospital name");
    requireText(city_, "City");
}
int Hospital::id() const { return id_; }
const std::string& Hospital::name() const { return name_; }
const std::string& Hospital::city() const { return city_; }
const std::string& Hospital::address() const { return address_; }
const std::string& Hospital::phone() const { return phone_; }
const std::string& Hospital::services() const { return services_; }
bool Hospital::verified() const { return verified_; }
void Hospital::setName(const std::string& name) { requireText(name, "Hospital name"); name_ = name; }
void Hospital::setCity(const std::string& city) { requireText(city, "City"); city_ = city; }

Doctor::Doctor(int id, std::string name, std::string specialization,
               std::string hospital, std::string city, std::string contact)
    : id_(id), name_(std::move(name)), specialization_(std::move(specialization)),
      hospital_(std::move(hospital)), city_(std::move(city)), contact_(std::move(contact)) {
    requireText(name_, "Doctor name");
}
int Doctor::id() const { return id_; }
const std::string& Doctor::name() const { return name_; }
const std::string& Doctor::specialization() const { return specialization_; }
const std::string& Doctor::hospital() const { return hospital_; }
const std::string& Doctor::city() const { return city_; }
const std::string& Doctor::contact() const { return contact_; }

BloodDonor::BloodDonor(int id, std::string name, std::string bloodGroup,
                       std::string city, std::string location, std::string contact,
                       bool consent, std::string availability)
    : id_(id), name_(std::move(name)), bloodGroup_(std::move(bloodGroup)),
      city_(std::move(city)), location_(std::move(location)),
      contact_(std::move(contact)), consent_(consent),
      availability_(std::move(availability)) {
    static const std::string groups[] = {"A+","A-","B+","B-","AB+","AB-","O+","O-"};
    bool valid = std::find(std::begin(groups), std::end(groups), bloodGroup_) != std::end(groups);
    if (!valid) throw std::invalid_argument("Invalid blood group");
}
int BloodDonor::id() const { return id_; }
const std::string& BloodDonor::name() const { return name_; }
const std::string& BloodDonor::bloodGroup() const { return bloodGroup_; }
const std::string& BloodDonor::city() const { return city_; }
const std::string& BloodDonor::location() const { return location_; }
std::string BloodDonor::publicContact() const { return consent_ ? contact_ : "Private - consent required"; }
bool BloodDonor::consent() const { return consent_; }
const std::string& BloodDonor::availability() const { return availability_; }

EmergencyRequest::EmergencyRequest(int id, int userId, std::string name,
                                   std::string contact, std::string category,
                                   std::string city, std::string location,
                                   std::string description, std::string status,
                                   std::string submittedAt)
    : id_(id), userId_(userId), name_(std::move(name)), contact_(std::move(contact)),
      category_(std::move(category)), city_(std::move(city)),
      location_(std::move(location)), description_(std::move(description)),
      status_(std::move(status)), submittedAt_(std::move(submittedAt)) {
    requireText(name_, "Emergency request name");
    requireText(contact_, "Emergency contact");
    requireText(category_, "Emergency category");
    requireText(city_, "Emergency city");
    requireText(location_, "Emergency location");
    requireText(description_, "Emergency description");
    requireText(status_, "Emergency status");
}
int EmergencyRequest::id() const { return id_; }
int EmergencyRequest::userId() const { return userId_; }
const std::string& EmergencyRequest::name() const { return name_; }
const std::string& EmergencyRequest::contact() const { return contact_; }
const std::string& EmergencyRequest::category() const { return category_; }
const std::string& EmergencyRequest::city() const { return city_; }
const std::string& EmergencyRequest::location() const { return location_; }
const std::string& EmergencyRequest::description() const { return description_; }
const std::string& EmergencyRequest::status() const { return status_; }
const std::string& EmergencyRequest::submittedAt() const { return submittedAt_; }
void EmergencyRequest::setStatus(const std::string& status) {
    requireText(status, "Emergency status");
    static const std::string statuses[] = {"Pending", "Under Review", "Resolved", "Closed"};
    if (std::find(std::begin(statuses), std::end(statuses), status) == std::end(statuses))
        throw std::invalid_argument("Invalid emergency status");
    status_ = status;
}

} // namespace pakcare
