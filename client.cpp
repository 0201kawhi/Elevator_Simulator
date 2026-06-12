#include <iostream>
#include <string>
#include <fstream>

const std::string IPC_FILE = "commands.txt";

int main() {
    std::cout << "=== CLIENT: Auto Dispatch Control Panel ===\n";
    std::cout << "Format: CUR,TAR (e.g., 3,8)\n"; // 介面提示更新
    std::cout << "Enter 'q' to quit\n";
    std::cout << "--------------------------------\n";

    std::string input;
    while (true) {
        std::cout << "Passenger Call > ";
        std::getline(std::cin, input);
        
        if (input == "q" || input == "Q") {
            std::cout << "Shutting down client..." << std::endl;
            break;
        }

        if (input.empty()) continue;

        std::ofstream outfile(IPC_FILE, std::ios::app);
        if (outfile.is_open()) {
            outfile << input << "\n";
            outfile.close();
            std::cout << "-> Call sent! Server will dispatch the nearest elevator.\n";
        } else {
            std::cout << "-> Error: Cannot communicate with Server.\n";
        }
    }

    return 0;
}