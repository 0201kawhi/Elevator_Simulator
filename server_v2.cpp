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
    bool up_stops[MAX_FLOORS + 1] = {false};   // 往上掃描時需要停靠的樓層
    bool down_stops[MAX_FLOORS + 1] = {false}; // 往下掃描時需要停靠的樓層
    std::vector<int> pending_targets[MAX_FLOORS + 1]; // 這裡可以用來記錄每個樓層的具體目標樓層
    std::mutex array_mtx;
    std::condition_variable cv;
    bool running;
    std::thread worker;

    // --- 內部輔助函式：判斷上方或下方是否還有任務 ---
    bool has_tasks_above() {
        for (int i = current_floor + 1; i <= MAX_FLOORS; ++i) {
            if (up_stops[i] || down_stops[i]) return true;
        }
        return false;
    }

    bool has_tasks_below() {
        for (int i = current_floor - 1; i >= 1; --i) {
            if (up_stops[i] || down_stops[i]) return true;
        }
        return false;
    }

    bool has_any_task() {
        for (int i = 1; i <= MAX_FLOORS; ++i) {
            if (up_stops[i] || down_stops[i]) return true;
        }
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
            if (up_stops[i]) count++;
            if (down_stops[i]) count++;
        }
        return count;
    }

    void add_task(int start_floor, int target_floor) {
        {
            std::lock_guard<std::mutex> lock(array_mtx);
            
            // 1. 先只點亮外面的「大廳叫車鈕」
            if (target_floor > start_floor) {
                up_stops[start_floor] = true;
            } else if (target_floor < start_floor) {
                down_stops[start_floor] = true;
            }
            
            // 2. 把乘客的目標樓層偷偷記下來，等他上車再幫他按
            pending_targets[start_floor].push_back(target_floor);
        }
        cv.notify_one();
        print_at(display_column, "[" + name + "] Task Added: " + std::to_string(start_floor) + "->" + std::to_string(target_floor));
    }

    void display_floor() {
        std::string dir_str = (direction == 1) ? "^" : ((direction == -1) ? "v" : "-");
        print_at(display_column, "[" + name + "] Floor: " + std::to_string(current_floor) + " [" + dir_str + "]");
    }

    // 背景執行緒核心邏輯：LOOK 掃描演算法
    void process_tasks() {
        while (true) {
            std::unique_lock<std::mutex> lock(array_mtx);
            cv.wait(lock, [this] { return has_any_task() || !running; });
            
            if (!running && !has_any_task()) return;

            // 如果原本在靜止待命 (IDLE)，決定起步方向
            if (direction == 0) {
                if (up_stops[current_floor] || down_stops[current_floor]) {
                    // 任務剛好在當前樓層，下一圈再處理
                } else {
                    direction = has_tasks_above() ? 1 : -1;
                }
            }

            // 檢查當前樓層是否需要停靠開門
            bool stopped = false;
            bool highest_task = !has_tasks_above(); // 上方是否已無任務
            bool lowest_task = !has_tasks_below();  // 下方是否已無任務

            if (direction == 1) { // 向上掃描中
                // 停靠條件：有人要往上，或者這裡是所有任務的最高點（需要轉向去載要往下的人）
                if (up_stops[current_floor] || (down_stops[current_floor] && highest_task)) {
                    up_stops[current_floor] = false;
                    if (highest_task) down_stops[current_floor] = false;
                    stopped = true;
                }
            } else if (direction == -1) { // 向下掃描中
                // 停靠條件：有人要往下，或者這裡是所有任務的最低點
                if (down_stops[current_floor] || (up_stops[current_floor] && lowest_task)) {
                    down_stops[current_floor] = false;
                    if (lowest_task) up_stops[current_floor] = false;
                    stopped = true;
                }
            } else if (direction == 0) { // 靜止時直接開門載客
                if (up_stops[current_floor]) { 
                    up_stops[current_floor] = false; 
                    stopped = true; direction = 1; 
                }
                else if (down_stops[current_floor]) { 
                    down_stops[current_floor] = false; 
                    stopped = true; direction = -1; 
                }
            }

            if (stopped) {
                print_at(display_column, "[" + name + "] Ding! Doors open at " + std::to_string(current_floor));
                
                // --- 新增：乘客上車！幫他們按車廂內的目標樓層按鈕 ---
                for (int target : pending_targets[current_floor]) {
                    if (target > current_floor) up_stops[target] = true;
                    else if (target < current_floor) down_stops[target] = true;
                }
                pending_targets[current_floor].clear(); // 清空在這層樓等車的紀錄
                // ------------------------------------------------

                lock.unlock(); 
                std::this_thread::sleep_for(std::chrono::seconds(1)); 
                lock.lock();   
            }

            // 更新下一步方向 (如果上方沒任務了，就掉頭往下)
            if (direction == 1 && !has_tasks_above()) {
                direction = has_tasks_below() ? -1 : 0;
            } else if (direction == -1 && !has_tasks_below()) {
                direction = has_tasks_above() ? 1 : 0;
            }

            // 移動到下一層
            if (direction != 0) {
                lock.unlock(); // 移動時解鎖，這段時間完全可以接收新任務
                std::this_thread::sleep_for(std::chrono::seconds(1)); // 模擬移動時間
                current_floor += direction;
                display_floor();
            } else {
                print_at(display_column, "[" + name + "] Idle.");
            }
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