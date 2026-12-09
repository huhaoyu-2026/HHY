# 蜂鸣器状态机作业（野火指南者 STM32F103VET6 / 标准库 SPL）

## 一、硬件依据（来自 野火_指南者原理图_2020-05-06.pdf）

- 蜂鸣器电路位于原理图第 3 页右下，网络标号 **BEEP PA8**。
- PA8 经限流电阻 R119(10K) 接 S8050（Q4）基极，三极管驱动蜂鸣器 BEEP1，续流二极管 D5(IN4148)。
- **控制引脚：PA8；电平：高电平鸣响，低电平停止。**
- 系统时钟：外部 8MHz 晶振，倍频到 72MHz；SysTicks 配为 1ms 中断一次。

> 说明：视频口播中曾提到 PB5，但对照原理图实际连接为 **PA8**，本工程以原理图为准。

## 二、文件结构

| 文件 | 作用 |
| --- | --- |
| `delay.h` / `delay.c` | SysTick 滴答延时，`Delay_a(ms)` 自定义毫秒延时 |
| `beep.h` / `beep.c` | 蜂鸣器 PA8 初始化与开/关 |
| `main.c` | 枚举 + switch-case 状态机，实现响 100ms、停 100ms 交替鸣叫 |

## 三、加入 Keil 工程的步骤

1. 在 Keil uVision5 打开你的野火指南者标准库工程。
2. 把 `delay.c`、`beep.c` 加入工程 Source Group（`.h` 无需加入，保证头文件路径包含本目录即可）。
3. 在工程 Include Paths 中添加本文件夹 `D:\胡\Demo_Code`。
4. 确认 `stm32f10x_gpio.h`、`stm32f10x_rcc.h` 等标准库文件已纳入工程。
5. 若 `stm32f10x_it.c` 已有 `SysTick_Handler`，把 `g_ms_ticks++;` 移到该中断里，删除 `delay.c` 中的同名函数，避免重复定义。
6. 编译下载，蜂鸣器应“响 0.1s、停 0.1s”循环交替。

## 四、调整方式

- 鸣叫 / 停顿时长：改 `main.c` 中 `Delay_a(100)` 的数值即可（单位 ms）。
- 若实测蜂鸣器电平相反（低电平响），把 `beep.c` 里 `Beep_Init` 默认电平与 `Beep_On/Off` 的置位/复位对调。

## 五、Git 提交到 GitHub（对应视频一流程）

仓库尚未建立，先在 GitHub 网页新建空仓库（不要勾选 README/.gitignore/license），拿到仓库地址后，在本目录执行：

```bash
git init
git add .
git commit -m "蜂鸣器状态机作业"
git remote add origin <你的仓库地址.git>
git push -u origin main
```

后续改动提交：

```bash
git add .
git commit -m "提交说明"
git push origin main
git pull origin main
```
