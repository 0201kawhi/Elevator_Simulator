#include <iostream>
#include <thread>
#include <chrono>
#include <vector>
#include <string>
#include <sstream>
#include <mutex>
#include <fstream>
#include <cmath>
#include <condition_variable>

#ifdef _WIN32
#include <windows.h>
void enableVirtualTerminal() {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE) return;
    DWORD dwMode = 0;
    if (!GetConsoleMode(hOut, &dwMode)) return;
    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(hOut, dwMode);
}
#endif

std::mutex cout_mutex;
const std::string IPC_FILE = "commands.txt";
const int MAX_FLOORS = 10; // 假設大樓最高 10 樓

void print_at(int col, const std::string& msg) {
    std::lock_guard<std::mutex> lock(cout_mutex);
    std::cout << "\033[" << col << "G| " << msg << std::endl;
}

// ==========================================
// 電梯類別 (LOOK 演算法實作)
// ==========================================
class Elevator {
private:
    // 取代 Queue：使用布林陣列來記錄各樓層是否需要停靠
    bool stops[MAX_FLOORS + 1] = {false};
    std::vector<int> pending_targets[MAX_FLOORS + 1];

    std::mutex array_mtx;
    std::condition_variable cv;
    bool running;
    std::thread worker;

    // --- 內部輔助函式：判斷上方或下方是否還有任務 ---
    bool has_tasks_above() {
        for(int i=current_floor+1; i<=MAX_FLOORS; i++)
            if(stops[i])  return true;

        return false;
    }

    bool has_tasks_below() {
        for(int i=current_floor-1; i>=1; i--)
            if(stops[i]) return true;

        return false;
    }

    bool has_any_task() {
        for(bool s:stops)
            if(s) return true;
        return false;
    }

public:
    std::string name;
    int current_floor; 
    int display_column; 
    int direction; // 1 (UP), -1 (DOWN), 0 (IDLE)

    Elevator(std::string n, int col) : name(n), current_floor(1), display_column(col), direction(0), running(true) {
        worker = std::thread(&Elevator::process_tasks, this);
    }

    ~Elevator() {
        {
            std::lock_guard<std::mutex> lock(array_mtx);
            running = false;
        }
        cv.notify_one();
        if(worker.joinable()) worker.join();
    }

    // 計算這台電梯目前身上背了幾個停靠站 (用來做派車負載平衡)
    int get_task_count() {
        std::lock_guard<std::mutex> lock(array_mtx);
        int count = 0;
        for (int i = 1; i <= MAX_FLOORS; ++i) {
            if (stops[i]) count++;
        }
        return count;
    }

    void add_task(int start,int target){
    {
        std::lock_guard<std::mutex> lock(array_mtx);
        stops[start]=true;
        pending_targets[start].push_back(target);
    }

        cv.notify_one();
    }

    void display_floor() {
        std::string dir_str = (direction == 1) ? "^" : ((direction == -1) ? "v" : "-");
        print_at(display_column, "[" + name + "] Floor: " + std::to_string(current_floor) + " [" + dir_str + "]");
    }

    // 背景執行緒核心邏輯：LOOK 掃描演算法
    void process_tasks() {
        while (running) {

            std::unique_lock<std::mutex> lock(array_mtx);
            cv.wait(lock,[&]{
                return has_any_task() || !running;
            });

            if (!running) break;

            // 到站
            if (stops[current_floor]) {
                stops[current_floor]=false;
                print_at(display_column, "["+name+"] Open @ " + std::to_string(current_floor));

                // 乘客上車
                for(auto target: pending_targets[current_floor])
                    stops[target]=true;
                pending_targets[current_floor].clear();

                lock.unlock();
                std::this_thread::sleep_for( std::chrono::seconds(1) );
                lock.lock();
            }

            // 決定方向
            if (direction==0) {
                if (has_tasks_above())
                    direction=1;
                else if (has_tasks_below())
                    direction=-1;
            }

            // 換方向
            if ( direction==1 && !has_tasks_above() )
                direction=-1;
            else if ( direction==-1 && !has_tasks_below() )
                direction=1;
            // 沒任務
            if ( !has_tasks_above() && !has_tasks_below() ) {
                direction=0;
                continue;
            }

            lock.unlock();

            std::this_thread::sleep_for(
                std::chrono::seconds(1)
            );

            current_floor += direction;
            display_floor();
        }
    }
};


int main() {
#ifdef _WIN32
    enableVirtualTerminal();
#endif

    std::ofstream init_file(IPC_FILE, std::ios::trunc);
    init_file.close();

    Elevator e1("E1", 5);
    Elevator e2("E2", 45);

    std::cout << "=== SERVER: Boolean Array LOOK Algorithm ===\n";
    std::cout << "Waiting for commands (e.g., '3,8') from Client...\n";
    std::cout << "------------------------------------------------------------------\n";

    int processed_lines = 0;

    while (true) {
        std::ifstream infile(IPC_FILE);
        std::string line;
        int current_line = 0;

        while (std::getline(infile, line)) {
            if (current_line >= processed_lines) {
                std::stringstream ss(line);
                std::string item;
                std::vector<std::string> parts;
                while (std::getline(ss, item, ',')) { parts.push_back(item); }

                if (parts.size() == 2) {
                    try {
                        int start_f = std::stoi(parts[0]);
                        int target_f = std::stoi(parts[1]);

                        int e1_tasks = e1.get_task_count();
                        int e2_tasks = e2.get_task_count();

                        Elevator* chosen_elevator = nullptr;
                        if (e1_tasks < e2_tasks) chosen_elevator = &e1;
                        else if (e2_tasks < e1_tasks) chosen_elevator = &e2;
                        else {
                            int dist1 = std::abs(e1.current_floor - start_f);
                            int dist2 = std::abs(e2.current_floor - start_f);
                            chosen_elevator = (dist1 <= dist2) ? &e1 : &e2;
                        }
                        chosen_elevator->add_task(start_f, target_f);
                    } catch (...) {}
                }
                processed_lines++;
            }
            current_line++;
        }
        infile.close();
        std::this_thread::sleep_for(std::chrono::milliseconds(200)); 
    }
    return 0;
}