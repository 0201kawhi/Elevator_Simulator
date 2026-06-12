# Dual Elevator Concurrent Simulator 雙電梯併發模擬器

這是一個基於 **C++** 開發的終端機雙電梯模擬系統。本專案採用 **Client-Server 架構**，實作了真實世界電梯所使用的 **LOOK 排程演算法**，並透過多執行緒技術達成兩台電梯的獨立併發運作與負載平衡。

## ✨ 核心特色 (Features)

* **真實電梯排程 (LOOK Algorithm)**：揚棄傳統且低效的 FIFO 佇列，改用 **布林陣列 (Boolean Arrays)** 來記錄樓層停靠狀態。電梯會保持同方向持續掃描，順路載客，直到前方無任務才進行折返。
* **多執行緒併發 (Multithreading)**：使用 C++11 `std::thread` 為每台電梯建立獨立的背景 Worker 執行緒，確保電梯移動與伺服器接收指令互不阻塞。
* **執行緒安全 (Thread Safety)**：運用 `std::mutex`、`std::lock_guard` 與 `std::condition_variable` 保護共享資源（終端機輸出與任務陣列）。
* **遠端控制架構 (Client-Server IPC)**：將系統拆分為「控制台 (Client)」與「監控端 (Server)」。兩支程式透過共享檔案 (`commands.txt`) 進行行程間通訊，達成雙視窗的遠端派車模擬。
* **ANSI 終端機 UI**：不依賴任何外部圖形化套件，純粹使用 ANSI 終端機控制碼 (`\033[<col>G`) 達成動態排版更新。

## 🛠️ 技術棧 (Tech Stack)

* **語言**: C++11 (或以上)
* **標準函式庫**: `<thread>`, `<mutex>`, `<condition_variable>`, `<atomic>`, `<fstream>`, `<chrono>`
* **跨平台支援**: 針對 Windows 環境內建開啟 Virtual Terminal Processing 以支援 ANSI 控制碼。

## 🚀 系統架構 (Architecture)

1. **Server (`server.cpp`)**:
* 包含派車大腦與電梯實體邏輯。
* 持續輪詢監聽 `commands.txt` 的新指令。
* 透過比較兩台電梯的任務負載與物理距離，進行智慧派車。


2. **Client (`client.cpp`)**:
* 提供簡潔的輸入介面，負責將使用者的呼叫指令 (`起點,終點`) 附加寫入至 `commands.txt`，交由 Server 處理。


## 💻 如何編譯與執行 (Build & Run)

### 1. 編譯程式碼

請開啟終端機，確認已安裝支援 C++11 的編譯器 (如 GCC/MinGW)，並在專案目錄下執行以下指令：

```bash
# 編譯 Server 端
g++ -std=c++11 -pthread server_v2.cpp -o server

# 編譯 Client 端
g++ -std=c++11 client.cpp -o client

```

### 2. 啟動模擬器

請**開啟兩個獨立的終端機視窗**，並切換至編譯後的執行檔目錄：

* **視窗 1 (啟動 Server)**:
這將開啟電梯監控畫面，電梯的移動狀態會在此動態顯示。
```bash
./server

```

*(若需安全關閉 Server，請直接按下 `Ctrl+C`，系統會觸發攔截器優雅地關閉背景執行緒。)*
* **視窗 2 (啟動 Client)**:
這將開啟操作面板。
```bash
./client

```

## 🎮 使用說明 (Usage)

在 Client 端的視窗中，依照格式 `當前樓層,目標樓層` 進行輸入。

**操作範例：**

```text
Passenger Call > 3,8    (代表乘客在 3 樓，想要搭去 8 樓)
Passenger Call > 9,2    (代表乘客在 9 樓，想要搭去 2 樓)

```
