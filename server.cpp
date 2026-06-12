#include <iostream>
#include <thread>
#include <chrono>
#include <vector>
#include <string>
#include <sstream>
#include <mutex>
#include <fstream>
#include <cmath>
#include <queue>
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

void print_at(int col, const std::string& msg) {
    // std::lock_guard<std::mutex> lock(cout_mutex);
    std::cout << "\033[" << col << "G| " << msg << std::endl;
}

// ==========================================
// 電梯類別 (內建獨立的 Worker Thread 與 Queue)
// ==========================================
class Elevator {
private:
    std::queue<std::pair<int, int>> tasks; // 任務佇列 {出發樓層, 目標樓層}
    std::mutex queue_mtx;                  // 保護佇列的互斥鎖
    std::condition_variable cv;            // 條件變數，用來喚醒電梯
    bool running;                          // 控制執行緒的開關
    bool idle;                             // 電梯是否閒置 (沒有任務)
    std::thread worker;                    // 電梯專屬的背景執行緒

public:
    std::string name;
    int current_floor; 
    int display_column; //顯示欄位，一號電梯在第5欄，二號電梯在第45欄

    Elevator(std::string n, int col) : name(n), current_floor(1), display_column(col), running(true), idle(true) {
        // 物件建立時，立刻啟動背景執行緒去處理佇列
        worker = std::thread(&Elevator::process_tasks, this);
    }

    ~Elevator() {
        {
            std::lock_guard<std::mutex> lock(queue_mtx);
            running = false;
        }
        cv.notify_one();
        if(worker.joinable()) worker.join();
    }

    // 取得目前佇列中有多少任務 (用來做派車判斷)
    int get_task_count() {
        std::lock_guard<std::mutex> lock(queue_mtx);
        return tasks.size();
    }

    bool isidle() {
        return idle;
    }

    // 將新任務加入這台電梯的佇列
    void add_task(int start_floor, int target_floor) {
        int current_queue_size;
        {
            std::lock_guard<std::mutex> lock(queue_mtx);
            tasks.push({start_floor, target_floor});
            current_queue_size = tasks.size();
        }
        cv.notify_one(); // 喚醒正在休眠的電梯執行緒
        
        print_at(display_column, "[" + name + "] Task Queued: " + std::to_string(start_floor) + "->" + std::to_string(target_floor) + " (Pending: " + std::to_string(current_queue_size) + ")");
    }

    void display_floor() {
        print_at(display_column, "[" + name + "] Current floor: " + std::to_string(current_floor));
    }

    // 背景執行緒的核心邏輯：不斷從 Queue 拿出任務來執行
    void process_tasks() {
        while (true) {
            std::pair<int, int> current_task;

            {
                // 等待任務到來
                std::unique_lock<std::mutex> lock(queue_mtx);
                cv.wait(lock, [this] { return !tasks.empty() || !running; });
                
                if (!running && tasks.empty()) return; // 系統關閉
                
                current_task = tasks.front();
                tasks.pop();
            }

            int start_floor = current_task.first;
            int target_floor = current_task.second;
            idle = false; // 開始執行任務，電梯不閒置

            // 階段 1：接客
            if (current_floor != start_floor) {
                print_at(display_column, "[" + name + "] Heading to pick up at floor " + std::to_string(start_floor));
                int step1 = (start_floor > current_floor) ? 1 : -1;
                for (int f = current_floor + step1; f != start_floor + step1; f += step1) {
                    std::this_thread::sleep_for(std::chrono::seconds(1)); 
                    current_floor = f;
                    display_floor();
                }
            }

            // 階段 2：前往目標
            print_at(display_column, "[" + name + "] Boarded. Moving " + std::to_string(start_floor) + " -> " + std::to_string(target_floor));
            if (start_floor != target_floor) {
                int step2 = (target_floor > start_floor) ? 1 : -1;
                for (int f = start_floor + step2; f != target_floor + step2; f += step2) {
                    std::this_thread::sleep_for(std::chrono::seconds(1)); 
                    current_floor = f;
                    display_floor();
                }
            }
            
            print_at(display_column, "[" + name + "] Ding! Arrived at " + std::to_string(target_floor));

            // 檢查是否還有後續任務
            int remaining = get_task_count();
            if (remaining > 0) {
                print_at(display_column, "[" + name + "] " + std::to_string(remaining) + " tasks remaining. Starting next...");
            } else {
                idle = true;
                print_at(display_column, "[" + name + "] Idle. Waiting for tasks.");
            }
        }
    }
};

// ==========================================
// 伺服器主程式 (派車邏輯)
// ==========================================
int main() {
#ifdef _WIN32
    enableVirtualTerminal();
#endif

    std::ofstream init_file(IPC_FILE, std::ios::trunc);
    init_file.close();

    Elevator e1("E1", 5);
    Elevator e2("E2", 45);

    std::cout << "=== SERVER: Queued Auto Dispatching ===\n";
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
                while (std::getline(ss, item, ',')) {
                    parts.push_back(item);
                }
                
                if (parts.size() == 2) {
                    int start_f = std::stoi(parts[0]);
                    int target_f = std::stoi(parts[1]);

                    // --- 智慧派車邏輯：負載平衡 + 距離計算 ---
                    int e1_tasks = e1.get_task_count();
                    int e2_tasks = e2.get_task_count();
                    bool e1_idle = e1.isidle();
                    bool e2_idle = e2.isidle();
                    Elevator* chosen_elevator = nullptr;

                    if (e1_tasks < e2_tasks) {
                        chosen_elevator = &e1; // E1 比較閒
                    } else if (e2_tasks < e1_tasks) {
                        chosen_elevator = &e2; // E2 比較閒
                    } else if (e1_idle && !e2_idle) {
                        chosen_elevator = &e1; // E1 閒，E2 忙
                    } else if (e2_idle && !e1_idle) {
                        chosen_elevator = &e2; // E2 閒，E1 忙
                    } else {
                        // 兩台一樣閒 (或一樣忙)，選物理距離近的
                        int dist1 = std::abs(e1.current_floor - start_f);
                        int dist2 = std::abs(e2.current_floor - start_f);
                        chosen_elevator = (dist1 <= dist2) ? &e1 : &e2;
                    }

                    // 將任務放進該電梯的 Queue
                    chosen_elevator->add_task(start_f, target_f);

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