#include <iostream>
#include <fstream>
#include <string>
#include <sstream>
#include <thread>
#include <vector>
#include <mutex>
#include <algorithm>
#include <cstring>
#include <winsock2.h>
#include <ws2tcpip.h>
#include "json.hpp"

#pragma comment(lib, "ws2_32.lib")
using json = nlohmann::json;
using namespace std;

const int PORT = 8000;
mutex data_mtx;

// 和截图统计项对齐
struct Student {
    int id;
    string name;
    string cls;
};
struct ClassInfo {
    int id;
    string className;
};
struct Score {
    int id;
    int stuId;
    string subject;
    double value;
};
struct Dorm {
    int id;
    string dormName;
};
struct Course {
    int id;
    string courseName;
};
struct Task {
    int id;
    string taskName;
};
struct FileRecord {
    int id;
    string title;
};
struct Feedback {
    int id;
    string content;
};
struct Admin {
    string username;
    string password;
};

vector<Student> students;
vector<ClassInfo> classes;
vector<Score> scores;
vector<Dorm> dorms;
vector<Course> courses;
vector<Task> tasks;
vector<FileRecord> fileRecords;
vector<Feedback> feedbacks;
vector<Admin> admins;

// 持久化保存
void saveData() {
    lock_guard<mutex> lk(data_mtx);
    json j;
    for (auto& s : students)
        j["students"].push_back({ {"id", s.id}, {"name", s.name}, {"cls", s.cls} });
    for (auto& c : classes)
        j["classes"].push_back({ {"id", c.id}, {"name", c.className} });
    for (auto& sc : scores)
        j["scores"].push_back({ {"id", sc.id}, {"stuId", sc.stuId}, {"sub", sc.subject}, {"val", sc.value} });
    for (auto& d : dorms)
        j["dorms"].push_back({ {"id", d.id}, {"name", d.dormName} });
    for (auto& co : courses)
        j["courses"].push_back({ {"id", co.id}, {"name", co.courseName} });
    for (auto& t : tasks)
        j["tasks"].push_back({ {"id", t.id}, {"name", t.taskName} });
    for (auto& f : fileRecords)
        j["files"].push_back({ {"id", f.id}, {"title", f.title} });
    for (auto& fb : feedbacks)
        j["feedbacks"].push_back({ {"id", fb.id}, {"content", fb.content} });
    for (auto& ad : admins)
        j["admins"].push_back({ {"user", ad.username}, {"pwd", ad.password} });

    ofstream f("data.json");
    if (f.is_open())
        f << j.dump(4);
}

// 加载数据
void loadData() {
    lock_guard<mutex> lk(data_mtx);
    ifstream f("data.json");
    if (!f.is_open()) {
        // 默认管理员
        admins.push_back({ "admin", "123456" });
        saveData();
        return;
    }
    json j;
    try {
        j = json::parse(f);
    }
    catch (...) {
        return;
    }
    students.clear(); classes.clear(); scores.clear();
    dorms.clear(); courses.clear(); tasks.clear();
    fileRecords.clear(); feedbacks.clear(); admins.clear();

    if (j.contains("students"))
        for (auto& x : j["students"]) students.push_back({ x["id"], x["name"], x["cls"] });
    if (j.contains("classes"))
        for (auto& x : j["classes"]) classes.push_back({ x["id"], x["name"] });
    if (j.contains("scores"))
        for (auto& x : j["scores"]) scores.push_back({ x["id"], x["stuId"], x["sub"], x["val"] });
    if (j.contains("dorms"))
        for (auto& x : j["dorms"]) dorms.push_back({ x["id"], x["name"] });
    if (j.contains("courses"))
        for (auto& x : j["courses"]) courses.push_back({ x["id"], x["name"] });
    if (j.contains("tasks"))
        for (auto& x : j["tasks"]) tasks.push_back({ x["id"], x["name"] });
    if (j.contains("files"))
        for (auto& x : j["files"]) fileRecords.push_back({ x["id"], x["title"] });
    if (j.contains("feedbacks"))
        for (auto& x : j["feedbacks"]) feedbacks.push_back({ x["id"], x["content"] });
    if (j.contains("admins"))
        for (auto& x : j["admins"]) admins.push_back({ x["user"], x["pwd"] });
}

string makeResponse(const string& body, const string& ctype = "text/html;charset=utf-8") {
    ostringstream oss;
    oss << "HTTP/1.1 200 OK\r\n"
        << "Content-Type: " << ctype << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    return oss.str();
}

string getIndexHtml() {
    lock_guard<mutex> lk(data_mtx);
    ostringstream html;
    html << R"(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<title>学生信息管理系统</title>
<style>
*{box-sizing:border-box;margin:0;padding:0;font-family:system-ui}
body{background:#f4f7fa;padding:20px}
.wrap{max-width:1000px;margin:0 auto;background:#fff;padding:30px;border-radius:16px;box-shadow:0 2px 12px #0002}
h2{text-align:center;margin-bottom:24px;color:#222}
.grid{display:grid;grid-template-columns:repeat(4,1fr);gap:16px}
.card{border:1px solid #e5e7eb;padding:20px;text-align:center;border-radius:12px;background:#fafafa}
.card .num{font-size:28px;font-weight:bold;color:#0f766e;margin-top:8px}
</style>
</head>
<body>
<div class="wrap">
<h2>欢迎使用学生信息管理系统</h2>
<div class="grid">
  <div class="card">在校学生<div class="num">)" << students.size() << R"(</div></div>
  <div class="card">班级信息<div class="num">)" << classes.size() << R"(</div></div>
  <div class="card">成绩记录<div class="num">)" << scores.size() << R"(</div></div>
  <div class="card">课程时段<div class="num">)" << courses.size() << R"(</div></div>
  <div class="card">宿舍记录<div class="num">)" << dorms.size() << R"(</div></div>
  <div class="card">任务安排<div class="num">)" << tasks.size() << R"(</div></div>
  <div class="card">资料记录<div class="num">)" << fileRecords.size() << R"(</div></div>
  <div class="card">意见反馈<div class="num">)" << feedbacks.size() << R"(</div></div>
</div>
<p style="margin-top:20px;text-align:center">C++20 + Winsock2 HTTP Server + JSON 持久化</p>
</div>
</body>
</html>
)";
    return html.str();
}

string getStatJson() {
    lock_guard<mutex> lk(data_mtx);
    json ret;
    ret["student"] = students.size();
    ret["class"] = classes.size();
    ret["score"] = scores.size();
    ret["course"] = courses.size();
    ret["dorm"] = dorms.size();
    ret["task"] = tasks.size();
    ret["file"] = fileRecords.size();
    ret["feedback"] = feedbacks.size();
    return ret.dump();
}

void handleClient(SOCKET clientSock) {
    char buf[4096]{};
    int recvLen = recv(clientSock, buf, sizeof(buf) - 1, 0);
    if (recvLen <= 0) {
        closesocket(clientSock);
        return;
    }
    string req(buf);
    string method, path, ver;
    istringstream iss(req);
    iss >> method >> path >> ver;

    string resp;
    if (path == "/" || path == "/login") {
        resp = makeResponse(getIndexHtml());
    }
    else if (path == "/api/stat") {
        resp = makeResponse(getStatJson(), "application/json;charset=utf-8");
    }
    else {
        resp = makeResponse("<h1>404 Not Found</h1>");
    }
    send(clientSock, resp.c_str(), static_cast<int>(resp.size()), 0);
    closesocket(clientSock);
}

void runServer() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        cerr << "WSAStartup failed\n";
        return;
    }
    SOCKET serverFd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverFd == INVALID_SOCKET) {
        cerr << "socket create failed\n";
        WSACleanup();
        return;
    }
    u_long opt = 1;
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(serverFd, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        cerr << "bind error\n";
        closesocket(serverFd);
        WSACleanup();
        return;
    }
    if (listen(serverFd, 10) == SOCKET_ERROR) {
        cerr << "listen error\n";
        closesocket(serverFd);
        WSACleanup();
        return;
    }
    cout << "服务运行在 http://127.0.0.1:" << PORT << endl;
    loadData();

    while (true) {
        SOCKET c = accept(serverFd, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        thread([c]() {
            handleClient(c);
            }).detach();
    }
    closesocket(serverFd);
    WSACleanup();
}

int main() {
    runServer();
    return 0;
}
