const API = "/api";
const token = () => localStorage.getItem("pakcare_token");
const authHeaders = () => ({ "Content-Type": "application/json", "X-Session-Token": token() || "" });

function toast(message) {
  const el = document.getElementById("toast");
  el.textContent = message;
  el.classList.add("show");
  setTimeout(() => el.classList.remove("show"), 2600);
}

async function api(path, options = {}) {
  const response = await fetch(API + path, options);
  let data = {};
  try { data = await response.json(); } catch (_) {}
  if (!response.ok) throw new Error(data.error || data.message || "Request failed");
  return data;
}

let locationData = { provinces: [], districts: [], cities: [], specializations: [] };

async function loadLocationData() {
  try {
    const [provinces, districts, cities, specializations] = await Promise.all([
      api("/locations/provinces"),
      api("/locations/districts"),
      api("/locations/cities"),
      api("/specializations")
    ]);
    locationData = { provinces, districts, cities, specializations };
    bindLocationDropdowns();
    loadEmergencyLocationFilters();
    const specializationSelect = document.getElementById("doctorSpecialization");
    if (specializationSelect) {
      specializationSelect.innerHTML = `<option value="">All specializations</option>` +
        specializations.map(row => `<option value="${escapeHtml(row.name)}">${escapeHtml(row.name)}</option>`).join("");
    }
  } catch (error) {
    toast("Could not load Pakistan location data");
  }
}

function optionsHtml(rows, selected = "", label = "Select") {
  return `<option value="">${label}</option>` + rows.map(row =>
    `<option value="${escapeHtml(row.name)}"${row.name === selected ? " selected" : ""}>${escapeHtml(row.name)}</option>`
  ).join("");
}

function cityOptionsHtml(rows, selected = "") {
  const cities = [...new Map(
    rows.map(row => [row.name, row])
  ).values()].sort((a, b) => a.name.localeCompare(b.name));

  return `<option value="">Clear / Select city</option>` + cities.map(row =>
    `<option value="${escapeHtml(row.name)}"${row.name === selected ? " selected" : ""}>${escapeHtml(row.name)}</option>`
  ).join("");
}

function bindLocationDropdowns() {
  document.querySelectorAll("[data-location-group]").forEach(group => {
    const province = group.querySelector("[data-location-province]");
    const city = group.querySelector("[data-location-city]");
    if (!province) return;

    const selectedProvince = province.value;
    const selectedCity = city ? city.value : "";

    province.innerHTML = optionsHtml(locationData.provinces, selectedProvince, "Clear / Select province");
    if (city) {
      const cities = selectedProvince
        ? locationData.cities.filter(row => row.province === selectedProvince)
        : locationData.cities;
      city.innerHTML = cityOptionsHtml(cities, selectedCity);
    }

    if (province.dataset.locationBound === "true") return;
    province.dataset.locationBound = "true";
    province.addEventListener("change", () => {
      const cities = province.value
        ? locationData.cities.filter(row => row.province === province.value)
        : locationData.cities;
      if (city) city.innerHTML = cityOptionsHtml(cities);
    });
  });
}

function escapeHtml(value) {
  return String(value ?? "").replace(/[&<>"']/g, char => ({
    "&":"&amp;", "<":"&lt;", ">":"&gt;", '"':"&quot;", "'":"&#39;"
  }[char]));
}

async function openHospitalDetail(id) {
  try {
    const row = await api(`/hospitals/${id}`);
    const source = row.source_url ? `<p><a href="${escapeHtml(row.source_url)}" target="_blank" rel="noopener">Official source</a></p>` : "";
    document.getElementById("detailDialogBody").innerHTML = `
      <span class="tag">${escapeHtml(row.category || "Public medical facility")}</span>
      <h2>${escapeHtml(row.name)}</h2>
      <p><strong>${escapeHtml(row.city)}, ${escapeHtml(row.district)}</strong><br>${escapeHtml(row.province)}</p>
      <p>${escapeHtml(row.address)}</p>
      <p><strong>Departments:</strong> ${escapeHtml(row.departments || row.services)}</p>
      ${row.phone ? `<p><strong>Phone:</strong> ${escapeHtml(row.phone)}</p>` : ""}
      ${row.website ? `<p><a href="${escapeHtml(row.website)}" target="_blank" rel="noopener">Official website</a></p>` : ""}
      ${row.emergency_department == 1 ? "<p><strong>Emergency department:</strong> Verified listing</p>" : ""}
      ${source}<p><strong>Verification:</strong> ${escapeHtml(row.verification_status)} ${row.verification_date ? `(${escapeHtml(row.verification_date)})` : ""}</p>`;
    document.getElementById("detailDialog").showModal();
  } catch (error) { toast(error.message); }
}

async function openDoctorDetail(id) {
  try {
    const row = await api(`/doctors/${id}`);
    const source = row.source_url ? `<p><a href="${escapeHtml(row.source_url)}" target="_blank" rel="noopener">Official source</a></p>` : "";
    document.getElementById("detailDialogBody").innerHTML = `
      <span class="tag">${escapeHtml(row.verification_status || "Unverified")}</span>
      <h2>${escapeHtml(row.name)}</h2>
      <p><strong>${escapeHtml(row.specialization)}</strong></p>
      <p>${escapeHtml(row.qualifications || "Qualifications not verified")}</p>
      <p><strong>Affiliation:</strong> ${escapeHtml(row.hospital_affiliation)} — ${escapeHtml(row.city)}, ${escapeHtml(row.district)}, ${escapeHtml(row.province)}</p>
      ${row.appointment_info ? `<p><strong>Appointment:</strong> ${escapeHtml(row.appointment_info)}</p>` : ""}
      ${row.contact ? `<p><strong>Official contact:</strong> ${escapeHtml(row.contact)}</p>` : ""}
      ${source}<p><strong>Last verification:</strong> ${escapeHtml(row.verification_date || "Not available")}</p>`;
    document.getElementById("detailDialog").showModal();
  } catch (error) { toast(error.message); }
}

function showView(name) {
  document.querySelectorAll("[data-section]").forEach(section => {
    section.classList.toggle("hidden", section.dataset.section !== name);
  });
  document.getElementById("mainNav").classList.remove("open");
  window.scrollTo({ top: 0, behavior: "smooth" });
  if (name === "hospitals") loadHospitals();
  if (name === "donors") loadDonors();
  if (name === "doctors") loadDoctors();
  if (name === "contacts") loadContacts();
  if (name === "dashboard") loadUserDashboard();
  if (name === "admin") loadAdminDashboard();
  document.querySelector("footer").classList.toggle("hidden", ["dashboard","admin"].includes(name));
  document.querySelector(".site-header").classList.toggle("hidden", ["dashboard","admin"].includes(name));
}

document.addEventListener("click", event => {
  const viewButton = event.target.closest("[data-view]");
  if (viewButton) showView(viewButton.dataset.view);
});

document.getElementById("menuToggle").addEventListener("click", () => {
  document.getElementById("mainNav").classList.toggle("open");
});

async function loadHospitals(params = {}) {
  const query = new URLSearchParams(params);
  try {
    const rows = await api("/hospitals?" + query);
    document.getElementById("hospitalResults").innerHTML = rows.length ? rows.map(row => `
      <article class="record-card">
        <span class="tag">${row.demo == 1 || String(row.name || "").startsWith("Demo ") ? "Demo Record - Not Verified" : (row.verified == 1 ? "Verified" : "Details to verify")}</span>
        <h3>${escapeHtml(row.name)}</h3>
        <p><strong>${escapeHtml(row.city)}</strong><br>${escapeHtml(row.address)}</p>
        <p>${escapeHtml(row.services)}</p>
        ${row.phone ? `<p>☎ ${escapeHtml(row.phone)}</p>` : ""}
        <button class="btn btn-ghost" type="button" onclick="openHospitalDetail(${row.id})">View details</button>
      </article>`).join("") : `<div class="privacy-note">No hospitals match this search. Administrators can add verified facility records.</div>`;
  } catch (error) { toast(error.message); }
}

document.getElementById("hospitalSearch").addEventListener("submit", event => {
  event.preventDefault();
  loadHospitals(Object.fromEntries(new FormData(event.currentTarget)));
});

async function loadDonors(params = {}) {
  const query = new URLSearchParams(params);
  try {
    const rows = await api("/donors?" + query);
    document.getElementById("donorResults").innerHTML = rows.length ? rows.map(row => `
      <article class="record-card">
        <span class="tag">${escapeHtml(row.blood_group)}</span>
        <h3>${escapeHtml(row.name)}</h3>
        <p><strong>${escapeHtml(row.city)}</strong><br>${escapeHtml(row.location)}</p>
        <p>Availability: ${escapeHtml(row.availability)}${String(row.name || "").startsWith("Demo ") ? "" : " (unconfirmed)"}</p>
        ${row.consent == 1 && row.contact ? `<p>☎ ${escapeHtml(row.contact)}</p>` : `<p>Contact private — consent required</p>`}
      </article>`).join("") : `<div class="privacy-note">No donor records match this search. Please verify donation eligibility with a medical professional.</div>`;
  } catch (error) { toast(error.message); }
}

document.getElementById("donorSearch").addEventListener("submit", event => {
  event.preventDefault();
  loadDonors(Object.fromEntries(new FormData(event.currentTarget)));
});

document.getElementById("donorRegisterForm").addEventListener("submit", async event => {
  event.preventDefault();
  if (!token()) { showView("login"); toast("Log in before registering as a donor"); return; }
  const data = Object.fromEntries(new FormData(event.currentTarget));
  data.consent = data.consent === "true";
  const message = document.getElementById("donorRegisterMessage");
  try {
    await api("/donors/register", {method:"POST",headers:authHeaders(),body:JSON.stringify(data)});
    message.textContent = "Donor registration submitted.";
    event.currentTarget.reset();
  } catch (error) { message.textContent = error.message; }
});

async function loadDoctors(params = {}) {
  const query = new URLSearchParams(params);
  try {
    const rows = await api("/doctors?" + query);
    document.getElementById("doctorResults").innerHTML = rows.length ? rows.map(row => `
      <article class="record-card">
        <span class="tag">${row.demo == 1 || String(row.name || "").startsWith("Dr. Demo ") ? "Demo Record - Not Verified" : escapeHtml(row.specialization)}</span>
        <h3>${escapeHtml(row.name)}</h3>
        <p><strong>${escapeHtml(row.hospital_affiliation)}</strong><br>${escapeHtml(row.city)}</p>
        ${row.contact ? `<p>Contact / appointment: ${escapeHtml(row.contact)}</p>` : ""}
        <button class="btn btn-ghost" type="button" onclick="openDoctorDetail(${row.id})">View profile</button>
      </article>`).join("") : `<div class="privacy-note">No doctor records match this search.</div>`;
  } catch (error) { toast(error.message); }
}

document.getElementById("doctorSearch").addEventListener("submit", event => {
  event.preventDefault();
  loadDoctors(Object.fromEntries(new FormData(event.currentTarget)));
});

async function loadContacts() {
  const province = document.getElementById("emergencyProvince")?.value || "";
  const district = document.getElementById("emergencyDistrict")?.value || "";
  const city = document.getElementById("emergencyCity")?.value || "";
  const category = document.querySelector(".emergency-category-card.active")?.dataset.category || "";
  const search = document.querySelector("#contactFilter input[name='search']")?.value || "";
  const params = { province, district, city, category, search };
  const query = new URLSearchParams(Object.fromEntries(Object.entries(params).filter(([, value]) => value)));
  try {
    const rows = await api("/contacts?" + query);
    document.getElementById("contactResultCount").textContent = `${rows.length} service${rows.length === 1 ? "" : "s"} found`;
    document.getElementById("contactResults").innerHTML = rows.length ? rows.map(row => {
      const status = row.demo == 1 ? "Demo record" : (row.verification_status || "Unverified");
      const location = [row.city, row.district, row.province].filter(Boolean).join(", ") || row.coverage || "Coverage to confirm";
      const callButton = row.number
        ? `<a class="emergency-call-button" href="tel:${escapeHtml(String(row.number).replace(/[^0-9+]/g, ""))}"><span>Call now</span><strong>${escapeHtml(row.number)}</strong></a>`
        : "";
      return `
        <article class="emergency-record-card">
          <div class="emergency-record-top">
            <span class="emergency-status ${row.demo == 1 ? "demo" : ""}">${escapeHtml(status)}</span>
            <span class="emergency-category-label">${escapeHtml(row.category)}</span>
          </div>
          <h3>${escapeHtml(row.name)}</h3>
          <p class="emergency-location"><span>Coverage</span>${escapeHtml(location)}</p>
          ${row.coverage ? `<p class="emergency-coverage">${escapeHtml(row.coverage)}</p>` : ""}
          ${callButton}
          <div class="emergency-source">
            ${row.source_url ? `<a href="${escapeHtml(row.source_url)}" target="_blank" rel="noopener">Official source</a>` : `<span>Official source not available</span>`}
            <small>Last verified: ${escapeHtml(row.verification_date || "Not available")}</small>
          </div>
        </article>`;
    }).join("") : `
      <div class="emergency-empty">
        <strong>No matching emergency service found</strong>
        <p>Try a different province, district or city. Do not delay urgent care while searching.</p>
      </div>`;
  } catch (error) { toast(error.message); }
}

function loadEmergencyLocationFilters() {
  const province = document.getElementById("emergencyProvince");
  const district = document.getElementById("emergencyDistrict");
  const city = document.getElementById("emergencyCity");
  if (!province || !district || !city) return;

  const provinceList = document.getElementById("emergencyProvinceList");
  const districtList = document.getElementById("emergencyDistrictList");
  const cityList = document.getElementById("emergencyCityList");

  provinceList.innerHTML = [...new Map(locationData.provinces.map(row => [row.name,row])).values()]
    .sort((a,b) => a.name.localeCompare(b.name))
    .map(row => `<option value="${escapeHtml(row.name)}"></option>`).join("");
  districtList.innerHTML = [...new Map(locationData.districts.map(row => [row.name,row])).values()]
    .sort((a,b) => a.name.localeCompare(b.name))
    .map(row => `<option value="${escapeHtml(row.name)}"></option>`).join("");
  cityList.innerHTML = [...new Map(locationData.cities.map(row => [row.name,row])).values()]
    .sort((a,b) => a.name.localeCompare(b.name))
    .map(row => `<option value="${escapeHtml(row.name)}"></option>`).join("");

  province.oninput = () => {
    const districts = province.value
      ? locationData.districts.filter(row => row.province === province.value)
      : locationData.districts;
    district.value = "";
    city.value = "";
    districtList.innerHTML = [...new Map(districts.map(row => [row.name,row])).values()]
      .sort((a,b) => a.name.localeCompare(b.name))
      .map(row => `<option value="${escapeHtml(row.name)}"></option>`).join("");
    cityList.innerHTML = "";
    loadContacts();
  };

  district.oninput = () => {
    const cities = district.value
      ? locationData.cities.filter(row => row.district === district.value)
      : province.value
        ? locationData.cities.filter(row => row.province === province.value)
        : locationData.cities;
    city.value = "";
    cityList.innerHTML = [...new Map(cities.map(row => [row.name,row])).values()]
      .sort((a,b) => a.name.localeCompare(b.name)).map(row =>
        `<option value="${escapeHtml(row.name)}"></option>`
      ).join("");
    loadContacts();
  };

  city.oninput = () => loadContacts();
}

document.getElementById("contactFilter")?.addEventListener("submit", event => {
  event.preventDefault();
  loadContacts();
});

document.querySelectorAll(".emergency-category-card").forEach(card => {
  card.addEventListener("click", () => {
    document.querySelectorAll(".emergency-category-card").forEach(item => item.classList.remove("active"));
    card.classList.add("active");
    loadContacts();
  });
});

document.getElementById("registerForm").addEventListener("submit", async event => {
  event.preventDefault();
  const form = event.currentTarget;
  const message = document.getElementById("registerMessage");
  try {
    await api("/register", { method:"POST", headers:{ "Content-Type":"application/json" }, body:JSON.stringify(Object.fromEntries(new FormData(form))) });
    message.textContent = "Account created successfully.";
    form.reset();
    setTimeout(() => showView("login"), 700);
  } catch (error) { message.textContent = error.message; }
});

document.getElementById("loginForm").addEventListener("submit", async event => {
  event.preventDefault();
  const message = document.getElementById("loginMessage");
  try {
    const data = await api("/login", { method:"POST", headers:{ "Content-Type":"application/json" }, body:JSON.stringify(Object.fromEntries(new FormData(event.currentTarget))) });
    localStorage.setItem("pakcare_token", data.token);
    localStorage.setItem("pakcare_user", JSON.stringify(data.user));
    updateNavigation();
    toast("Login successful");
    showView(data.user.role === "admin" ? "admin" : "dashboard");
  } catch (error) { message.textContent = error.message; }
});

function updateNavigation() {
  const stored = localStorage.getItem("pakcare_user");
  if (!stored) return;
  const user = JSON.parse(stored);
  document.getElementById("navActions").innerHTML = `
    <button class="btn btn-ghost" data-view="${user.role === "admin" ? "admin" : "dashboard"}">${escapeHtml(user.name)}</button>
    <button class="btn btn-primary" id="navLogout">Log out</button>`;
  document.getElementById("navLogout").addEventListener("click", logout);
}

async function logout() {
  await fetch(API + "/logout", { method:"POST", headers:{"X-Session-Token":token() || ""} }).catch(() => {});
  localStorage.removeItem("pakcare_token");
  localStorage.removeItem("pakcare_user");
  location.reload();
}

document.getElementById("logoutButton").addEventListener("click", logout);
document.getElementById("adminLogout").addEventListener("click", logout);

async function loadUserDashboard() {
  if (!token()) { showView("login"); return; }
  const user = JSON.parse(localStorage.getItem("pakcare_user") || "{}");
  document.getElementById("dashboardName").textContent = user.name || "Patient";
  try {
    const requests = await api("/emergency", { headers:authHeaders() });
    const cards = [
      ["Total Requests", requests.length],
      ["Pending", requests.filter(r => r.status === "Pending").length],
      ["Under Review", requests.filter(r => r.status === "Under Review").length],
      ["Resolved", requests.filter(r => r.status === "Resolved").length],
      ["Closed", requests.filter(r => r.status === "Closed").length]
    ];
    document.getElementById("userStats").innerHTML = cards.map(([label,count]) => `<article class="stat-card"><strong>${count}</strong><span>${label}</span></article>`).join("");
    document.getElementById("recentRequests").innerHTML = requests.length ? `<table class="admin-table"><thead><tr><th>Category</th><th>City</th><th>Status</th></tr></thead><tbody>${requests.slice(0,5).map(r => `<tr><td>${escapeHtml(r.category)}</td><td>${escapeHtml(r.city)}</td><td>${escapeHtml(r.status)}</td></tr>`).join("")}</tbody></table>` : "<p>No emergency requests submitted yet.</p>";
  } catch (error) { toast(error.message); showView("login"); }
}

document.getElementById("emergencyForm").addEventListener("submit", async event => {
  event.preventDefault();
  if (!token()) { showView("login"); return; }
  const message = document.getElementById("emergencyMessage");
  try {
    await api("/emergency", { method:"POST", headers:authHeaders(), body:JSON.stringify(Object.fromEntries(new FormData(event.currentTarget))) });
    message.textContent = "Your request was submitted successfully.";
    event.currentTarget.reset();
  } catch (error) { message.textContent = error.message; }
});

async function loadAdminDashboard() {
  if (!token()) { showView("login"); return; }
  try {
    const stats = await api("/admin/stats", { headers:authHeaders() });
    document.getElementById("adminStats").innerHTML = [
      ["Users",stats.users],["Hospitals",stats.hospitals],["Doctors",stats.doctors],
      ["Donors",stats.donors],["Requests",stats.emergency]
    ].map(([label,count]) => `<article class="stat-card"><strong>${count}</strong><span>${label}</span></article>`).join("");
  } catch (error) { toast(error.message); showView("login"); }
}

async function adminLoad(type) {
  document.getElementById("adminPanelTitle").textContent =
    type === "emergency" ? "Emergency Requests" :
    type === "contacts" ? "Emergency Contacts" :
    type[0].toUpperCase()+type.slice(1);
  document.getElementById("addAdminRecord").classList.toggle("hidden", !["hospitals","doctors","donors","contacts"].includes(type));
  const content = document.getElementById("adminContent");
  if (type === "overview") {
    content.innerHTML = `<p>Manage real application records using the modules in the sidebar.</p>`;
    return;
  }
  if (type === "users") {
    const rows = await api("/admin/users", { headers:authHeaders() });
    content.innerHTML = `<table class="admin-table"><thead><tr><th>Name</th><th>Email</th><th>City</th><th>Role</th></tr></thead><tbody>${rows.map(r => `<tr><td>${escapeHtml(r.name)}</td><td>${escapeHtml(r.email)}</td><td>${escapeHtml(r.city)}</td><td>${escapeHtml(r.role)}</td></tr>`).join("")}</tbody></table>`;
    return;
  }
  const path = type === "emergency" ? "/emergency" : "/" + type;
  const rows = await api(path, { headers:authHeaders() });
  if (type === "emergency") {
    content.innerHTML = `<table class="admin-table"><thead><tr><th>ID</th><th>Name</th><th>Category</th><th>City</th><th>Status</th><th>Action</th></tr></thead><tbody>${rows.map(r => `<tr><td>${r.id}</td><td>${escapeHtml(r.name)}</td><td>${escapeHtml(r.category)}</td><td>${escapeHtml(r.city)}</td><td>${escapeHtml(r.status)}</td><td><select onchange="updateEmergencyStatus(${r.id},this.value)"><option ${r.status==="Pending"? "selected":""}>Pending</option><option ${r.status==="Under Review"? "selected":""}>Under Review</option><option ${r.status==="Resolved"? "selected":""}>Resolved</option><option ${r.status==="Closed"? "selected":""}>Closed</option></select> <button class="danger" onclick="deleteEmergency(${r.id})">Delete</button></td></tr>`).join("")}</tbody></table>`;
  } else {
    window.adminRecordsById = Object.fromEntries(rows.map(r => [r.id, r]));
    content.innerHTML = `<table class="admin-table"><thead><tr><th>Name / Group</th><th>Details</th><th>Actions</th></tr></thead><tbody>${rows.map(r => {
      const name = r.name || r.blood_group;
      const details = type === "hospitals" ? `${r.city} — ${r.address}` :
        type === "doctors" ? `${r.specialization} — ${r.city}` :
        type === "contacts" ? `${r.category} — ${r.number || "No public number"} — ${r.verification_status || "Unverified"}` :
        `${r.blood_group} — ${r.city}`;
      return `<tr><td>${escapeHtml(name)}</td><td>${escapeHtml(details)}</td><td><div class="table-actions"><button onclick="editAdminRecord('${type}',${r.id})">Edit</button><button class="danger" onclick="deleteAdminRecord('${type}',${r.id})">Delete</button></div></td></tr>`;
    }).join("")}</tbody></table>`;
  }
}

document.querySelectorAll("[data-admin]").forEach(button => button.addEventListener("click", () => {
  document.querySelectorAll("[data-admin]").forEach(b => b.classList.remove("active"));
  button.classList.add("active");
  adminLoad(button.dataset.admin);
}));

document.querySelectorAll("[data-dashboard]").forEach(button => button.addEventListener("click", () => {
  document.querySelectorAll("[data-dashboard]").forEach(b => b.classList.remove("active"));
  button.classList.add("active");
  if (button.dataset.dashboard === "emergency") {
    showView("emergency");
  } else {
    showView("dashboard");
  }
}));

window.updateEmergencyStatus = async (id,status) => {
  await api(`/emergency/${id}`, {method:"PUT",headers:authHeaders(),body:JSON.stringify({status})});
  toast("Request status updated");
  loadAdminDashboard();
};

window.deleteAdminRecord = async (type,id) => {
  if (!confirm("Delete this record?")) return;
  await api(`/${type}/${id}`, {method:"DELETE",headers:authHeaders()});
  toast("Record deleted");
  adminLoad(type);
  loadAdminDashboard();
};

window.deleteEmergency = async id => {
  if (!confirm("Delete this emergency request?")) return;
  await api(`/emergency/${id}`, {method:"DELETE",headers:authHeaders()});
  toast("Emergency request deleted");
  adminLoad("emergency");
  loadAdminDashboard();
};

function recordForm(type, record = {}) {
  let fields = "";
  if (type === "contacts") fields = `
    <label>Service name<input name="name" value="${escapeHtml(record.name||"")}" required></label>
    <label>Category<select name="category">
      ${["Ambulance & Medical Rescue","Government Hospital Emergency Departments","Fire & Rescue Services","Women & Child Medical Assistance","Blood Emergency Assistance","Disaster & Medical Relief"].map(category =>
        `<option ${record.category===category?"selected":""}>${escapeHtml(category)}</option>`
      ).join("")}
    </select></label>
    <label>Official emergency number<input name="number" value="${escapeHtml(record.number||"")}" placeholder="Leave blank if unverified"></label>
    <div data-location-group class="form-grid full">
      <label>Province<select name="province" data-location-province><option value="${escapeHtml(record.province||"")}">${escapeHtml(record.province||"All / coverage varies")}</option></select></label>
      <label>City<select name="city" data-location-city><option value="${escapeHtml(record.city||"")}">${escapeHtml(record.city||"All / coverage varies")}</option></select></label>
    </div>
    <label>District<input name="district" value="${escapeHtml(record.district||"")}"></label>
    <label>Coverage description<input name="coverage" value="${escapeHtml(record.coverage||"")}"></label>
    <label>Official source name<input name="source" value="${escapeHtml(record.source||"")}"></label>
    <label>Official source URL<input type="url" name="source_url" value="${escapeHtml(record.source_url||"")}"></label>
    <label>Verification status<select name="verification_status"><option ${record.verification_status==="Verified"?"selected":""}>Verified</option><option ${(!record.verification_status || record.verification_status==="Unverified")?"selected":""}>Unverified</option><option ${record.verification_status==="Official source reference"?"selected":""}>Official source reference</option></select></label>
    <label>Last verified date<input type="date" name="verification_date" value="${escapeHtml(record.verification_date||"")}"></label>
    <label>Record label<select name="demo"><option value="false" ${record.demo!=1?"selected":""}>Official / to verify</option><option value="true" ${record.demo==1?"selected":""}>Demo record</option></select></label>
    <label>Coverage scope<select name="nationwide"><option value="false" ${record.nationwide!=1?"selected":""}>Regional / verify coverage</option><option value="true" ${record.nationwide==1?"selected":""}>Verified nationwide</option></select></label>`;
  if (type === "hospitals") fields = `
    <label>Name<input name="name" value="${escapeHtml(record.name||"")}" required></label>
    <label>Category<input name="category" value="${escapeHtml(record.category||"Public medical facility")}"></label>
    <div data-location-group class="form-grid full">
      <label>Province<select name="province" data-location-province><option value="${escapeHtml(record.province||"")}">${escapeHtml(record.province||"Select province")}</option></select></label>
      <label>City<select name="city" data-location-city><option value="${escapeHtml(record.city||"")}">${escapeHtml(record.city||"Select city")}</option></select></label>
    </div>
    <label>Address<input name="address" value="${escapeHtml(record.address||"")}" required></label>
    <label>Phone<input name="phone" value="${escapeHtml(record.phone||"")}"></label>
    <label>Services<input name="services" value="${escapeHtml(record.services||"")}"></label>
    <label>Departments<input name="departments" value="${escapeHtml(record.departments||"")}"></label>
    <label>Official website<input name="website" value="${escapeHtml(record.website||"")}"></label>
    <label>Emergency department<select name="emergency_department"><option value="false">Not verified / No</option><option value="true" ${record.emergency_department==1?"selected":""}>Verified yes</option></select></label>
    <label>Source URL<input name="source_url" value="${escapeHtml(record.source_url||"")}"></label>
    <label>Verification status<input name="verification_status" value="${escapeHtml(record.verification_status||"Unverified")}"></label>
    <label>Verification date<input type="date" name="verification_date" value="${escapeHtml(record.verification_date||"")}"></label>`;
  if (type === "doctors") fields = `
    <label>Name<input name="name" value="${escapeHtml(record.name||"")}" required></label>
    <label>Specialization<input name="specialization" value="${escapeHtml(record.specialization||"")}" required></label>
    <label>Qualifications<input name="qualifications" value="${escapeHtml(record.qualifications||"")}"></label>
    <label>Hospital affiliation<input name="hospital_affiliation" value="${escapeHtml(record.hospital_affiliation||"")}" required></label>
    <div data-location-group class="form-grid full">
      <label>Province<select name="province" data-location-province><option value="${escapeHtml(record.province||"")}">${escapeHtml(record.province||"Select province")}</option></select></label>
      <label>City<select name="city" data-location-city><option value="${escapeHtml(record.city||"")}">${escapeHtml(record.city||"Select city")}</option></select></label>
    </div>
    <label>Official contact<input name="contact" value="${escapeHtml(record.contact||"")}"></label>
    <label>Appointment information<input name="appointment_info" value="${escapeHtml(record.appointment_info||"")}"></label>
    <label>Source URL<input name="source_url" value="${escapeHtml(record.source_url||"")}"></label>
    <label>Verification status<input name="verification_status" value="${escapeHtml(record.verification_status||"Unverified")}"></label>
    <label>Verification date<input type="date" name="verification_date" value="${escapeHtml(record.verification_date||"")}"></label>`;
  if (type === "donors") fields = `
    <label>Name<input name="name" value="${escapeHtml(record.name||"")}" required></label>
    <label>Blood group<select name="blood_group">${["A+","A-","B+","B-","AB+","AB-","O+","O-"].map(g=>`<option ${record.blood_group===g?"selected":""}>${g}</option>`).join("")}</select></label>
    <div data-location-group class="form-grid full">
      <label>Province<select name="province" data-location-province><option value="${escapeHtml(record.province||"")}">${escapeHtml(record.province||"Select province")}</option></select></label>
      <label>City<select name="city" data-location-city><option value="${escapeHtml(record.city||"")}">${escapeHtml(record.city||"Select city")}</option></select></label>
    </div>
    <label>Location<input name="location" value="${escapeHtml(record.location||"")}" required></label>
    <label>Contact<input name="contact" value="${escapeHtml(record.contact||"")}"></label>
    <label>Consent<select name="consent"><option value="false">No consent</option><option value="true" ${record.consent==1?"selected":""}>Consent given</option></select></label>
    <label>Availability<input name="availability" value="${escapeHtml(record.availability||"Unconfirmed")}"></label>`;
  return `<form id="adminRecordForm" class="form-grid">${fields}<button class="btn btn-primary full" type="submit">Save record</button></form>`;
}

document.getElementById("addAdminRecord").addEventListener("click", () => {
  const active = document.querySelector("[data-admin].active");
  const type = active.dataset.admin;
  document.getElementById("adminContent").innerHTML = recordForm(type);
  bindLocationDropdowns();
  bindAdminRecordForm(type, null);
});

window.editAdminRecord = (type,id) => {
  const record = window.adminRecordsById[id] || {};
  document.getElementById("adminContent").innerHTML = recordForm(type,record);
  bindLocationDropdowns();
  bindAdminRecordForm(type,id);
};

function bindAdminRecordForm(type,id) {
  document.getElementById("adminRecordForm").addEventListener("submit", async event => {
    event.preventDefault();
    const data = Object.fromEntries(new FormData(event.currentTarget));
    if (type === "donors") data.consent = data.consent === "true";
    if (type === "hospitals") data.emergency_department = data.emergency_department === "true";
    if (type === "contacts") {
      data.demo = data.demo === "true";
      data.nationwide = data.nationwide === "true";
    }
    await api(`/${type}${id ? "/"+id : ""}`, {method:id?"PUT":"POST",headers:authHeaders(),body:JSON.stringify(data)});
    toast(id ? "Record updated" : "Record added");
    adminLoad(type);
    loadAdminDashboard();
  });
}

updateNavigation();
loadLocationData();
const savedUser = JSON.parse(localStorage.getItem("pakcare_user") || "null");
if (savedUser && token()) showView(savedUser.role === "admin" ? "admin" : "dashboard");
