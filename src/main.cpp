#include "minikv/persistence.hpp"
#include "minikv/processor.hpp"
#include "minikv/storage.hpp"

#include <iostream>
#include <string>

int main() {
    minikv::Storage storage;
    minikv::Persistence persistence("minikv.aof");
    try {
        minikv::CommandProcessor processor(storage, persistence);
        bool authenticated = true;
        std::string line;
        while (std::cout << "minikv> " && std::getline(std::cin, line)) {
            const auto result = processor.execute_line(line, authenticated);
            std::cout << result.output;
            if (result.close_connection) {
                break;
            }
        }
    } catch (const std::exception& exception) {
        std::cerr << "(error) " << exception.what() << '\n';
        return 1;
    }
    return 0;
}
