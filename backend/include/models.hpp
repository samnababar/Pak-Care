#pragma once
#include <string>
#include <stdexcept>

namespace pakcare {

class User {
protected:
    int id_;
    std::string name_;
    std::string email_;
    std::string passwordHash_;
    std::string phone_;
    std::string city_;
    std::string address_;
    std::string role_;

public:
    User() : id_(0) {}
    User(int id, std::string name, std::string email, std::string phone,
         std::string city, std::string address, std::string role);
    virtual ~User() = default;

    int id() const;
    const std::string& name() const;
    const std::string& email() const;
    const std::string& role() const;
    const std::string& phone() const;
    const std::string& city() const;
    const std::string& address() const;

    void setName(const std::string& name);
    void setEmail(const std::string& email);
    void setPhone(const std::string& phone);
    void setCity(const std::string& city);
    void setAddress(const std::string& address);

    virtual std::string dashboardTitle() const;
};

class Patient : public User {
public:
    Patient();
    Patient(int id, std::string name, std::string email, std::string phone,
            std::string city, std::string address);
    std::string dashboardTitle() const override;
};

class Admin : public User {
public:
    Admin();
    Admin(int id, std::string name, std::string email, std::string phone,
          std::string city, std::string address);
    std::string dashboardTitle() const override;
};

class Hospital {
    int id_ = 0;
    std::string name_;
    std::string city_;
    std::string address_;
    std::string phone_;
    std::string services_;
    bool verified_ = false;

public:
    Hospital() = default;
    Hospital(int id, std::string name, std::string city, std::string address,
             std::string phone, std::string services, bool verified);
    int id() const;
    const std::string& name() const;
    const std::string& city() const;
    const std::string& address() const;
    const std::string& phone() const;
    const std::string& services() const;
    bool verified() const;

    void setName(const std::string& name);
    void setCity(const std::string& city);
};

class Doctor {
    int id_ = 0;
    std::string name_;
    std::string specialization_;
    std::string hospital_;
    std::string city_;
    std::string contact_;
public:
    Doctor() = default;
    Doctor(int id, std::string name, std::string specialization,
           std::string hospital, std::string city, std::string contact);
    int id() const;
    const std::string& name() const;
    const std::string& specialization() const;
    const std::string& hospital() const;
    const std::string& city() const;
    const std::string& contact() const;
};

class BloodDonor {
    int id_ = 0;
    std::string name_;
    std::string bloodGroup_;
    std::string city_;
    std::string location_;
    std::string contact_;
    bool consent_;
    std::string availability_;
public:
    BloodDonor() = default;
    BloodDonor(int id, std::string name, std::string bloodGroup,
               std::string city, std::string location, std::string contact,
               bool consent, std::string availability);
    int id() const;
    const std::string& name() const;
    const std::string& bloodGroup() const;
    const std::string& city() const;
    const std::string& location() const;
    std::string publicContact() const;
    bool consent() const;
    const std::string& availability() const;
};

class EmergencyRequest {
    int id_ = 0;
    int userId_ = 0;
    std::string name_;
    std::string contact_;
    std::string category_;
    std::string city_;
    std::string location_;
    std::string description_;
    std::string status_;
    std::string submittedAt_;
public:
    EmergencyRequest() = default;
    EmergencyRequest(int id, int userId, std::string name, std::string contact,
                     std::string category, std::string city, std::string location,
                     std::string description, std::string status,
                     std::string submittedAt);
    int id() const;
    int userId() const;
    const std::string& name() const;
    const std::string& contact() const;
    const std::string& category() const;
    const std::string& city() const;
    const std::string& location() const;
    const std::string& description() const;
    const std::string& status() const;
    const std::string& submittedAt() const;
    void setStatus(const std::string& status);
};

} // namespace pakcare
