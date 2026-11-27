#include <iostream>
#include <ostream>
#include <string>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>


bool parse_port(const std::string& str, uint16_t& out_port) {
    try {
        std::size_t pos = 0;
        int value = std::stoi(str, &pos);

        if (pos != str.size() || value < 1 || value > 65535){
            return false;
        }

        out_port = static_cast<uint16_t>(value);
        return true;
    } catch (const std::exception&)
    {
        return false;
    }
}

int main(int argc, char* argv[]) {

    if (argc != 3){
        std::cerr << "Usage: " << argv[0] << " <ip> <port>\n";
        return EXIT_FAILURE;
    }

    const std::string ip = argv[1];
    uint16_t port = 0;

    if (parse_port(argv[2], port)) {
        std::cerr << "Error: Invalid port '" << argv[2]
                  << "'. Expected a number between 1 and 65535.\n";
        return EXIT_FAILURE;
    }

    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 1) {
        std::perror("socket");
        return EXIT_FAILURE;
    }

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);

}