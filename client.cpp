// TW-Mailer Pro Client
// TCP client with LOGIN, SEND, LIST, READ, DEL and QUIT commands.

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <termios.h>
#include <cstdio>
#include <cerrno>
#include <iostream>
#include <string>
#include <limits>

static std::string readPassword() {
    std::string password;
    struct termios oldSettings{}, newSettings{};

    if (tcgetattr(STDIN_FILENO, &oldSettings) != 0) {
        std::getline(std::cin, password);
        return password;
    }

    newSettings = oldSettings;
    newSettings.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &newSettings) != 0) {
        std::getline(std::cin, password);
        return password;
    }

    std::cout.flush();
    char ch;
    while (read(STDIN_FILENO, &ch, 1) == 1) {
        if (ch == '\n' || ch == '\r') break;

        if (ch == 127 || ch == 8) {
            if (!password.empty()) {
                password.pop_back();
                std::cout << "\b \b" << std::flush;
            }
        } else {
            password += ch;
            std::cout << '*' << std::flush;
        }
    }

    // Restore terminal settings after password input.
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &oldSettings);
    std::cout << '\n';
    return password;
}

static bool sendAll(int fd, const std::string& s) {
    size_t offset = 0;
    while (offset < s.size()) {
        ssize_t n = send(fd, s.data() + offset, s.size() - offset, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        offset += static_cast<size_t>(n);
    }
    return true;
}

static bool readLine(int fd, std::string& s) {
    s.clear();
    char c;
    while (true) {
        ssize_t n = recv(fd, &c, 1, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        if (c == '\n') {
            if (!s.empty() && s.back() == '\r') s.pop_back();
            return true;
        }
        s += c;
    }
}

static bool response(int fd, std::string& s) {
    return readLine(fd, s);
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: ./twmailer-client <ip> <port>\n";
        return 1;
    }

    int port = 0;
    try {
        size_t used = 0;
        port = std::stoi(argv[2], &used);
        if (used != std::string(argv[2]).size() || port < 1 || port > 65535)
            throw std::out_of_range("port");
    } catch (...) {
        std::cerr << "Invalid port (expected 1..65535).\n";
        return 1;
    }

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return 1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));

    if (inet_pton(AF_INET, argv[1], &address.sin_addr) != 1) {
        std::cerr << "Invalid IPv4 address.\n";
        close(fd);
        return 1;
    }
    if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        perror("connect");
        close(fd);
        return 1;
    }

    std::string cmd;
    std::cout << "TW-Mailer connected.\n"
              << "Commands: LOGIN, SEND, LIST, READ, DEL, QUIT\n";

    while (true) {
        std::cout << "twmailer> ";
        if (!std::getline(std::cin, cmd)) break;

        if (cmd == "QUIT") {
            if (!sendAll(fd, "QUIT\n")) std::cerr << "Could not send QUIT.\n";
            break;
        } else if (cmd == "LOGIN") {
            std::string username, password, result;
            std::cout << "LDAP username: ";
            if (!std::getline(std::cin, username)) break;
            std::cout << "Password: ";
            password = readPassword();
            if (!sendAll(fd, "LOGIN\n" + username + "\n" + password + "\n")) break;
            if (!response(fd, result)) break;
            std::cout << result << "\n";
        } else if (cmd == "SEND") {
            std::string receiver, subject, line, body, result;
            std::cout << "Receiver: ";
            if (!std::getline(std::cin, receiver)) break;
            std::cout << "Subject (max 80): ";
            if (!std::getline(std::cin, subject)) break;
            std::cout << "Message (finish with a single dot on its own line):\n";
            while (std::getline(std::cin, line) && line != ".") body += line + "\n";
            if (!sendAll(fd, "SEND\n" + receiver + "\n" + subject + "\n" + body + ".\n")) break;
            if (!response(fd, result)) break;
            std::cout << result << "\n";
        } else if (cmd == "LIST") {
            std::string result;
            if (!sendAll(fd, "LIST\n") || !response(fd, result)) break;
            std::cout << "Messages: " << result << "\n";
            int count = 0;
            try { count = std::stoi(result); } catch (...) { continue; }
            for (int i = 1; i <= count; ++i) {
                if (!response(fd, result)) { close(fd); return 1; }
                std::cout << i << ": " << result << "\n";
            }
        } else if (cmd == "READ" || cmd == "DEL") {
            std::string id, result;
            std::cout << "Message number: ";
            if (!std::getline(std::cin, id)) break;
            if (!sendAll(fd, cmd + "\n" + id + "\n") || !response(fd, result)) break;
            std::cout << result << "\n";
            if (cmd == "READ" && result == "OK") {
                while (response(fd, result)) {
                    if (result == ".") break;
                    std::cout << result << "\n";
                }
            }
        } else {
            std::cout << "Unknown command. Use LOGIN/SEND/LIST/READ/DEL/QUIT.\n";
        }
    }

    close(fd);
    return 0;
}
