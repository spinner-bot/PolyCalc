# PolyCalc · 一元多项式运算器

数据结构课程设计 · C++17 / Win32 API · 零第三方依赖

一个基于**按指数升序单链表**的一元多项式运算器：支持多项式输入解析、合并同类项，以及加、减、乘、除（含商式与余式）四则运算，并附带一个用于批量演示与压力测试的自动化控制器。

作者：浪兮（GitHub [@spinner-bot](https://github.com/spinner-bot)）

## 功能一览

- 输入形如 `3x^2 - 2x + 1 + x^2` 的表达式，自动归一并合并同类项
- 多项式加、减、乘、除（长除法输出商式与余式）
- 链表的动态内存管理：有序插入、归并、遍历、释放
- 原生 Win32 图形界面，单文件实现，可直接对照讲解算法

## 目录结构

```
├── src/
│   ├── main.cpp            带 L1–L5 分级注释的主程序（答辩讲解版）
│   ├── main_no_comment.cpp 去除注释的主程序（提交/查阅版）
│   └── import_demo.cpp     批量演示控制器（读取 data/演示数据.txt）
├── data/演示数据.txt       演示用例集（1000 组）
├── scripts/
│   ├── 启动.bat            一键编译并启动主程序
│   └── 批量演示.bat        一键编译并启动演示控制器
├── archive/main.cpp.orig   加注释前的原始备份
└── specs/项目规范/         项目规范（版本管理规范）
```

## 快速开始

需要 Visual Studio（MSVC）或 MinGW g++。

- 主程序：双击 `scripts/启动.bat`（首次会自动编译 `PolyCalc.exe`，加参数 `rebuild` 可强制重新编译）
- 批量演示：双击 `scripts/批量演示.bat`（参数 `build` / `rebuild` 仅编译）

手动编译：

```
cl /nologo /EHsc /std:c++17 /utf-8 src\main.cpp /link /SUBSYSTEM:WINDOWS /OUT:PolyCalc.exe
g++ -std=c++17 src\main.cpp -o PolyCalc.exe -mwindows
```

## 文档

- [版本管理规范](specs/项目规范/版本管理规范.md)
