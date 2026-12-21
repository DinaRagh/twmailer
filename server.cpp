
// TW-Mailer Pro Server
// TCP sockets, fork(), LDAP login and file-based mail storage.

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <ldap.h>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

static std::string spool;

static const char *LDAP_URI =
    "ldap://ldap.technikum-wien.at:389";


// Send all data through the socket.
static bool sendAll(int fd, const std::string &s) {

    size_t off = 0;

    while (off < s.size()) {

        ssize_t n = send(
            fd,
            s.data() + off,
            s.size() - off,
            MSG_NOSIGNAL
        );

        if (n < 0 && errno == EINTR)
            continue;

        if (n <= 0)
            return false;

        off += static_cast<size_t>(n);
    }

    return true;
}


// Read one line from the socket.
static bool readLine(
    int fd,
    std::string &out,
    size_t limit = 1024 * 1024
) {

    out.clear();
    char c;

    while (out.size() < limit) {

        ssize_t n = recv(fd, &c, 1, 0);

        if (n < 0 && errno == EINTR)
            continue;

        if (n <= 0)
            return false;

        if (c == '\n') {

            if (!out.empty() && out.back() == '\r')
                out.pop_back();

            return true;
        }

        out.push_back(c);
    }

    return false;
}


// Check whether a username is valid.
static bool validUser(const std::string &s) {

    if (s.empty() || s.size() > 8)
        return false;

    for (unsigned char c : s) {

        if (!(
            (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9')
        ))
            return false;
    }

    return true;
}


// Return the directory of a user.
static std::string userDir(const std::string &u) {

    return spool + "/" + u;
}


// Create a directory.
static void ensureDir(const std::string &p) {

    mkdir(p.c_str(), 0700);
}


// Lock a file for synchronized access.
static int lockFile(const std::string &p) {

    int fd = open(
        p.c_str(),
        O_CREAT | O_RDWR,
        0600
    );

    if (fd >= 0 && flock(fd, LOCK_EX) != 0) {

        close(fd);
        return -1;
    }

    return fd;
}


// Release a file lock.
static void unlockFile(int fd) {

    if (fd >= 0) {

        flock(fd, LOCK_UN);
        close(fd);
    }
}


// Check whether an IP address is blacklisted.
static bool isBlacklisted(const std::string &ip) {

    int fd = lockFile(spool + "/.blacklist.lock");

    if (fd < 0)
        return false;

    std::ifstream in(spool + "/.blacklist");

    std::string line;
    bool blocked = false;

    const std::time_t now = std::time(nullptr);

    while (std::getline(in, line)) {

        std::istringstream ss(line);

        std::string saved;
        long long until;

        if (ss >> saved >> until) {

            if (saved == ip && until > now)
                blocked = true;
        }
    }

    unlockFile(fd);

    return blocked;
}


// Add an IP address to the blacklist for 60 seconds.
static void blacklistIp(const std::string &ip) {

    int fd = lockFile(spool + "/.blacklist.lock");

    if (fd < 0)
        return;

    std::vector<std::pair<std::string, long long>> entries;

    std::ifstream in(spool + "/.blacklist");

    std::string line;
    long long now = std::time(nullptr);

    while (std::getline(in, line)) {

        std::istringstream ss(line);

        std::string saved;
        long long until;

        if (ss >> saved >> until &&
            until > now &&
            saved != ip) {

            entries.push_back({saved, until});
        }
    }

    entries.push_back({ip, now + 60});

    std::ofstream out(
        spool + "/.blacklist",
        std::ios::trunc
    );

    for (auto &e : entries) {

        out << e.first << " "
            << e.second << "\n";
    }

    unlockFile(fd);
}


// Save or reset failed login attempts.
static int recordFailedAttempt(
    const std::string &ip,
    const std::string &user,
    bool reset
) {

    int fd = lockFile(spool + "/.attempts.lock");

    if (fd < 0)
        return 0;

    const std::string wanted = ip + "_" + user;

    std::vector<std::pair<std::string, int>> rows;

    std::ifstream in(spool + "/.attempts");

    std::string line;
    std::string key;

    int n;
    int count = 0;

    while (std::getline(in, line)) {

        std::istringstream ss(line);

        if (ss >> key >> n) {

            if (key == wanted)
                count = n;
            else
                rows.push_back({key, n});
        }
    }

    if (!reset)
        ++count;

    if (count > 0)
        rows.push_back({wanted, count});

    std::ofstream out(
        spool + "/.attempts",
        std::ios::trunc
    );

    for (const auto &row : rows) {

        out << row.first << " "
            << row.second << "\n";
    }

    unlockFile(fd);

    return count;
}


// Authenticate a user through the LDAP server.
static bool ldapLogin(
    const std::string &user,
    const std::string &password
) {
    LDAP *ld = nullptr;

    // Verbindung zum LDAP-Server herstellen.
    int rc = ldap_initialize(
        &ld,
        LDAP_URI
    );

    if (rc != LDAP_SUCCESS || !ld) {
        std::cerr << "LDAP initialize: "
                  << ldap_err2string(rc) << "\n";
        return false;
    }

    // LDAP Version 3 einstellen.
    int version = LDAP_VERSION3;

    rc = ldap_set_option(
        ld,
        LDAP_OPT_PROTOCOL_VERSION,
        &version
    );

    if (rc != LDAP_OPT_SUCCESS) {
        std::cerr << "LDAP version: "
                  << ldap_err2string(rc) << "\n";
        ldap_unbind_ext_s(ld, nullptr, nullptr);
        return false;
    }

    // TLS-Verbindung starten.
    rc = ldap_start_tls_s(ld, nullptr, nullptr);

    if (rc != LDAP_SUCCESS) {
        std::cerr << "LDAP TLS: "
                  << ldap_err2string(rc) << "\n";
        ldap_unbind_ext_s(ld, nullptr, nullptr);
        return false;
    }

    // Vollständige LDAP-Adresse des Benutzers.
    std::string dn =
        "uid=" + user +
        ",ou=people,dc=technikum-wien,dc=at";

    // Passwort für LDAP-Bind vorbereiten.
    struct berval cred;
    cred.bv_val = const_cast<char *>(password.c_str());
    cred.bv_len = password.size();

    // Mit Benutzername und Passwort anmelden.
    rc = ldap_sasl_bind_s(
        ld,
        dn.c_str(),
        LDAP_SASL_SIMPLE,
        &cred,
        nullptr,
        nullptr,
        nullptr
    );

    if (rc != LDAP_SUCCESS) {
        std::cerr << "LDAP bind: "
                  << ldap_err2string(rc) << "\n";
    }

    bool success = (rc == LDAP_SUCCESS);

    ldap_unbind_ext_s(ld, nullptr, nullptr);

    return success;
}


// Return all message files of a user.
static std::vector<std::string> messageFiles(
    const std::string &u
) {

    std::vector<std::string> files;

    std::string dir = userDir(u);

    DIR *d = opendir(dir.c_str());

    if (!d)
        return files;

    dirent *e;

    while ((e = readdir(d))) {

        std::string n = e->d_name;

        if (
            n.size() > 4 &&
            n.substr(n.size() - 4) == ".txt"
        ) {

            files.push_back(n);
        }
    }

    closedir(d);

    std::sort(
        files.begin(),
        files.end(),
        [](const std::string &a, const std::string &b) {

            return std::stoi(
                a.substr(0, a.size() - 4)
            ) < std::stoi(
                b.substr(0, b.size() - 4)
            );
        }
    );

    return files;
}


// Read a complete message from a file.
static bool readMessage(
    const std::string &path,
    std::string &content
) {

    std::ifstream in(path, std::ios::binary);

    if (!in)
        return false;

    std::ostringstream ss;

    ss << in.rdbuf();

    content = ss.str();

    return true;
}


// Handle one connected client.
static void handleClient(
    int fd,
    const std::string &ip
) {

    std::string line;
    std::string user;

    bool authenticated = false;

    while (readLine(fd, line, 4096)) {

        // QUIT closes the connection.
        if (line == "QUIT")
            break;


        // LOGIN command.
        if (line == "LOGIN") {

            std::string u;
            std::string p;

            if (
                !readLine(fd, u, 128) ||
                !readLine(fd, p, 4096) ||
                !validUser(u) ||
                isBlacklisted(ip)
            ) {

                sendAll(fd, "ERR\n");
                continue;
            }

            if (ldapLogin(u, p)) {

                user = u;
                authenticated = true;

                recordFailedAttempt(ip, u, true);

                sendAll(fd, "OK\n");
            }

            else {

                int attempts = recordFailedAttempt(
                    ip,
                    u,
                    false
                );

                if (attempts >= 3) {

                    blacklistIp(ip);

                    recordFailedAttempt(ip, u, true);
                }

                sendAll(fd, "ERR\n");
            }

            continue;
        }


        // All other commands require authentication.
        if (!authenticated) {

            sendAll(fd, "ERR\n");
            continue;
        }


        // SEND command.
        if (line == "SEND") {

            std::string receiver;
            std::string subject;
            std::string body;
            std::string l;

            if (
                !readLine(fd, receiver, 128) ||
                !readLine(fd, subject, 256) ||
                !validUser(receiver) ||
                subject.size() > 80
            ) {

                sendAll(fd, "ERR\n");
                continue;
            }

            bool ended = false;
            size_t total = 0;

            while (readLine(fd, l, 1024 * 1024)) {

                if (l == ".") {

                    ended = true;
                    break;
                }

                total += l.size() + 1;

                if (total > 16 * 1024 * 1024) {

                    ended = false;
                    break;
                }

                body += l + "\n";
            }

            if (!ended) {

                sendAll(fd, "ERR\n");
                continue;
            }

            std::string dir = userDir(receiver);

            ensureDir(dir);

            int lock = lockFile(spool + "/.store.lock");

            if (lock < 0) {

                sendAll(fd, "ERR\n");
                continue;
            }

            auto files = messageFiles(receiver);

            int id = 1;

            if (!files.empty()) {

                id = std::stoi(
                    files.back().substr(
                        0,
                        files.back().size() - 4
                    )
                ) + 1;
            }

            std::ostringstream name;

            name << dir << "/" << id << ".txt";

            std::ofstream out(
                name.str(),
                std::ios::binary
            );

           if (out) {
            out << "From: " << user << "\n";
            out << "To: " << receiver << "\n";
            out << "Subject: " << subject << "\n\n";
            out << body;

            out.close();

            if (out) {
                sendAll(fd, "OK\n");
            } else {
                sendAll(fd, "ERR\n");
            }
        }
        else {
            sendAll(fd, "ERR\n");
        }

            unlockFile(lock);
        }


        // LIST command.
        else if (line == "LIST") {

            int lock = lockFile(spool + "/.store.lock");

            auto files = messageFiles(user);

            sendAll(fd, std::to_string(files.size()) + "\n");

            for (const auto &f : files) {

                std::string c;

                if (
                    readMessage(
                        userDir(user) + "/" + f,
                        c
                    )
                ) {

                    size_t a = c.find("Subject: ");
                    size_t b = c.find('\n', a);

                    sendAll(
                        fd,
                        (
                            a == std::string::npos
                            ? "(no subject)"
                            : c.substr(a + 9, b - a - 9)
                        ) + "\n"
                    );
                }
            }

            unlockFile(lock);
        }


        // READ and DEL commands.
        else if (line == "READ" || line == "DEL") {

            std::string number;

            if (!readLine(fd, number, 32)) {

                sendAll(fd, "ERR\n");
                continue;
            }

            char *end = nullptr;

            long id = strtol(
                number.c_str(),
                &end,
                10
            );

            if (!end || *end || id < 1) {

                sendAll(fd, "ERR\n");
                continue;
            }

            std::string path =
                userDir(user) + "/" +
                std::to_string(id) + ".txt";

            int lock = lockFile(spool + "/.store.lock");

            if (line == "READ") {

                std::string c;

                if (readMessage(path, c)) {

                    sendAll(fd, "OK\n" + c + ".\n");
                }

                else {

                    sendAll(fd, "ERR\n");
                }
            }

            else {

                if (unlink(path.c_str()) == 0)
                    sendAll(fd, "OK\n");
                else
                    sendAll(fd, "ERR\n");
            }

            unlockFile(lock);
        }


        // Unknown command.
        else {

            sendAll(fd, "ERR\n");
        }
    }

    close(fd);
}


// Remove finished child processes.
static void reap(int) {

    while (waitpid(-1, nullptr, WNOHANG) > 0) {
    }
}


// Main server function.
int main(int argc, char **argv) {

    if (argc != 3) {

        std::cerr
            << "Usage: ./twmailer-server "
            << "<port> <mail-spool-directory>\n";

        return 1;
    }

    char *end = nullptr;

    long port = strtol(argv[1], &end, 10);

    if (
        !end ||
        *end ||
        port < 1 ||
        port > 65535
    ) {

        std::cerr << "Invalid port\n";
        return 1;
    }

    spool = argv[2];

    if (
        mkdir(spool.c_str(), 0700) < 0 &&
        errno != EEXIST
    ) {

        perror("mkdir");
        return 1;
    }

    // Handle terminated child processes.
    struct sigaction sa{};

    sa.sa_handler = reap;

    sigemptyset(&sa.sa_mask);

    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;

    sigaction(SIGCHLD, &sa, nullptr);

    signal(SIGPIPE, SIG_IGN);


    // Create TCP socket.
    int server = socket(AF_INET, SOCK_STREAM, 0);

    if (server < 0) {

        perror("socket");
        return 1;
    }

    int yes = 1;

    setsockopt(
        server,
        SOL_SOCKET,
        SO_REUSEADDR,
        &yes,
        sizeof(yes)
    );


    // Configure server address.
    sockaddr_in addr{};

    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);


    // Bind and listen.
    if (
        bind(
            server,
            reinterpret_cast<sockaddr *>(&addr),
            sizeof(addr)
        ) < 0 ||
        listen(server, 32) < 0
    ) {

        perror("bind/listen");

        close(server);

        return 1;
    }

    std::cout
        << "TW-Mailer Pro listening on port "
        << port << "\n";


    // Accept clients and create a child process.
    while (true) {

        sockaddr_in peer{};

        socklen_t len = sizeof(peer);

        int client = accept(
            server,
            reinterpret_cast<sockaddr *>(&peer),
            &len
        );

        if (client < 0) {

            if (errno == EINTR)
                continue;

            perror("accept");
            continue;
        }

        char ipbuf[INET_ADDRSTRLEN]{};

        inet_ntop(
            AF_INET,
            &peer.sin_addr,
            ipbuf,
            sizeof(ipbuf)
        );


        // Create a separate process for the client.
        pid_t pid = fork();

        if (pid == 0) {

            close(server);

            handleClient(client, ipbuf);

            _exit(0);
        }

        else if (pid > 0) {

            close(client);
        }

        else {

            perror("fork");

            close(client);
        }
    }

    close(server);

    return 0;
}
