# 超市商品库存管理系统

这是一个 C++11 商品库存管理程序，提供 Windows 桌面版和命令行版。两个版本使用相同的业务函数和 TSV 文件格式，最多管理 1,000 种商品。

## Windows 桌面版

双击项目目录中的 `supermarket-desktop.exe`。左侧可切换库存总览、商品管理、低库存预警和分类统计。总览展示库存指标、分类金额和库存状态。商品表支持搜索、按类别筛选和点击表头排序。选中商品后可编辑、入库或出库。

桌面版启动时会尝试读取同目录下的 `data/sample_products.txt`。可用右上角的按钮导入自己的库存文件、把变更保存到文件。载入示例、导入新文件或退出前，程序会在有未保存的修改时提示确认。

桌面版支持 Windows 10（1703 及以上）和 Windows 11。仪表板使用 Direct2D 和 DirectWrite，按显示器的 DPI 实时绘制文字、图表和跟随指针的局部高光。渲染优先使用硬件加速，硬件路径不可用时回退到软件渲染。编辑框、商品表和文件对话框使用 Windows 原生控件。

若需从源码构建，在项目根目录打开 PowerShell，使用 MinGW-w64 的 `g++` 和 `windres`。

```powershell
New-Item -ItemType Directory -Path build -Force | Out-Null
windres -I gui -i gui/windows.rc -o build/inventory-resource.o
g++ -O2 -std=c++11 -Wall -Wextra -Wpedantic -municode -mwindows -Iinclude gui/main.cpp gui/surface.cpp src/product.cpp src/stock.cpp src/query.cpp src/data_io.cpp build/inventory-resource.o -o supermarket-desktop.exe -lcomctl32 -lcomdlg32 -lgdi32 -lgdiplus -ldwmapi -ld2d1 -ldwrite
.\supermarket-desktop.exe
```

库存管理与图表分区参考 SuperMarketPro，局部高光参考 liquid-glass-webgl。 [SuperMarketPro](https://github.com/Mohamed-H7/SuperMarket-Management-System-Cpp#widgets) · [liquid-glass-webgl](https://github.com/martin65536/liquid-glass-webgl)

## 命令行版编译与运行

在项目根目录执行以下命令。使用支持 C++11 的 `g++`，源码和文本数据采用 UTF-8。

**Windows（PowerShell，MinGW-w64）**

```powershell
g++ -std=c++11 -Wall -Wextra -Wpedantic -Iinclude src/main.cpp src/product.cpp src/stock.cpp src/query.cpp src/data_io.cpp -o supermarket.exe
.\supermarket.exe
```

Windows 也可以直接运行目录内的 `supermarket.exe`。如果使用 VS Code，请将 MinGW-w64 的 `bin` 目录加入 `PATH`，并在项目根目录按 `Ctrl+Shift+B` 运行构建任务。

**Linux 或 macOS（终端）**

```sh
g++ -std=c++11 -Wall -Wextra -Wpedantic -Iinclude src/main.cpp src/product.cpp src/stock.cpp src/query.cpp src/data_io.cpp -o supermarket
./supermarket
```

## 命令行菜单

| 选项 | 功能 |
| --- | --- |
| 1–3 | 新增商品、修改商品信息、按编号查询 |
| 4–6 | 商品入库、商品出库、查看低库存预警 |
| 7–9 | 按名称关键词查找、按类别精确查找、按单价或库存排序 |
| 10–11 | 查看总体统计和分类统计 |
| 12–14 | 从文件导入、保存到文件、随机生成并追加商品 |
| 15 | 按录入顺序查看全部商品 |
| 0 | 退出 |

每次启动时商品表为空。选 `12` 导入文件，成功后会替换当前商品表。需要保留数据时，在退出前用 `13` 保存，下次启动再导入。路径可以是绝对路径，也可以是相对于运行目录的路径，支持中文及空格。在程序提示处直接输入路径。

## 商品与库存规则

- 商品编号唯一，按字符串精确匹配。编号、名称和类别不能为空或只含 ASCII 空白字符，其中也不能包含制表符、回车或换行。
- 单价用整数分录入和保存，允许范围为 `0` 至 `100000000` 分。例如输入 `300` 表示 `3.00` 元。
- 库存和预警值允许范围为 `0` 至 `1000000`。库存小于或等于预警值时，该商品会出现在低库存预警中。
- 新增商品时可以设定初始库存。修改商品只能更改名称、类别、单价和预警值。库存通过出入库操作增减。
- 出入库数量必须大于零。入库后库存不能超过上限，出库数量不能超过现有库存。
- 排序只影响显示，主排序值相同时按商品编号升序排列。统计显示商品记录数、库存总数量和库存总金额。库存总金额为各商品单价乘库存后的合计。
- 随机生成追加到当前商品表。容量不足时整批拒绝，生成的商品编号彼此唯一，也不会与已有编号重复。

## 导入与保存格式

使用 UTF-8 的制表符分隔文本（TSV）。第一行必须按下列顺序包含 6 列，列之间用实际的 Tab 分隔。参考 [示例数据](data/sample_products.txt)。

```text
id	name	category	price_fen	stock	warning_stock
1001	可乐	饮料	300	50	10
```

每行一条商品记录。单价、库存和预警值使用非负整数。支持带或不带 UTF-8 BOM 的文件、LF 或 CRLF 换行，以及末行没有换行的文件。仅含表头的文件可导入为空表。

导入时会检查每一行。文件内容无效、商品编号重复或超出容量时，当前商品表会保留。保存时先写入目标目录中的临时文件，全部写入并关闭成功后再替换目标文件。

## 快速验证

1. 选择 `12`，输入 `data/sample_products.txt`，再选择 `10`。应显示 3 种商品、库存总数量 78、库存总金额 450.00 元。
2. 选择 `6`。示例数据中只有洗衣液触发预警，库存为 8，预警值为 10。
3. 为商品 `1001` 入库 20 件再出库 8 件。库存应为 62。再尝试出库 100 件，应提示库存不足，库存保持 62。
4. 选择 `13` 保存到 `库存记录.txt`。退出并重新启动后，用 `12` 导入同一文件，再查看 `1001` 和总体统计，确认保存的数据可以恢复。

## 源码结构

| 路径 | 职责 |
| --- | --- |
| `include/inventory.h` | 商品结构、顺序表、状态和业务接口 |
| `gui/main.cpp` | Windows 库存窗口、图表、商品表和操作对话框 |
| `gui/surface.cpp` | 设备像素渲染、文字绘制和面板高光 |
| `src/main.cpp` | 命令行菜单、输入和结果显示 |
| `src/product.cpp` | 商品字段校验、编号查找、新增和修改 |
| `src/stock.cpp` | 入库、出库和低库存预警 |
| `src/query.cpp` | 名称与类别查询、排序、总体和分类统计 |
| `src/data_io.cpp` | 文件导入、保存和随机生成 |
| `data/sample_products.txt` | 可用于演示和验证的商品数据 |
