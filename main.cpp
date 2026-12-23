#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "TaskScheduler.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

/* 学习任务安排系统 —— 主程序
 *  负责界面：
 *    - 显示菜单
 *    - 读取并校验用户输入
 *    - 调用 TaskManager
 *    - 打印结果、写 schedule.txt
 *
 *  核心数据和算法在 TaskScheduler.h / TaskScheduler.cpp中
 */

namespace
{
const char *const DATA_FILE = "tasks.txt";    // 任务数据文件
const char *const PLAN_FILE = "schedule.txt"; // 安排结果文件

// 一.字符串工具函数 

// 去掉字符串首尾的空格、制表符、回车和换行
std::string trimText(const std::string &text)
{
    const std::string whiteSpace = " \t\r\n";
    std::size_t begin = text.find_first_not_of(whiteSpace);
    if (begin == std::string::npos)
    {
        return "";
    }
    std::size_t end = text.find_last_not_of(whiteSpace);
    return text.substr(begin, end - begin + 1);
}

// 检查字符串中是否包含控制字符（ASCII 0~31 和 127）
bool hasControlCharacter(const std::string &text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        unsigned char ch = static_cast<unsigned char>(text[i]);
        if (ch < 32 || ch == 127)
        {
            return true;
        }
    }
    return false;
}

// 严格解析整数：整个 text 必须恰好是一个整数
bool parseStrictInt(const std::string &text, int &value)
{
    if (text.empty())
    {
        return false;
    }
    std::istringstream input(text);
    int parsed = 0;
    char extra = '\0';
    if (!(input >> parsed))
    {
        return false;
    }
    if (input >> extra)
    {
        return false;
    }
    value = parsed;
    return true;
}

// 二.输入辅助函数 

// 读取一行输入。遇到输入结束返回 false。
bool readLine(const std::string &prompt, std::string &line)
{
    std::cout << prompt;
    if (!std::getline(std::cin, line))
    {
        std::cout << "\n";
        return false;
    }
    return true;
}

// 读取必填文本：不能为空，不能过长，不能有“|”和控制字符。
bool readRequiredText(const std::string &prompt, std::string &value)
{
    while (true)
    {
        std::string line;
        if (!readLine(prompt, line))
        {
            std::cout << "输入结束，操作取消。\n";
            return false;
        }
        line = trimText(line);

        if (line.empty())
        {
            std::cout << "输入不能为空，请重新输入。\n";
            continue;
        }
        if (line.find('|') != std::string::npos)
        {
            std::cout << "不能包含竖线“|”（它是数据文件的分隔符），请重新输入。\n";
            continue;
        }
        if (line.size() > static_cast<std::size_t>(MAX_TEXT_BYTES))
        {
            std::cout << "内容过长（最多 " << MAX_TEXT_BYTES << " 字节），请重新输入。\n";
            continue;
        }
        if (hasControlCharacter(line))
        {
            std::cout << "不能包含控制字符，请重新输入。\n";
            continue;
        }
        value = line;
        return true;
    }
}

// 修改任务时使用：直接回车表示保留当前值。
bool readRequiredTextWithDefault(const std::string &prompt,
                                 const std::string &current,
                                 std::string &value)
{
    while (true)
    {
        std::string line;
        std::cout << prompt << "（当前：" << current << "；直接回车保持不变）: ";
        if (!std::getline(std::cin, line))
        {
            std::cout << "\n输入结束，操作取消。\n";
            return false;
        }
        line = trimText(line);
        if (line.empty())
        {
            value = current;
            return true;
        }
        if (line.find('|') != std::string::npos)
        {
            std::cout << "不能包含竖线“|”，请重新输入。\n";
            continue;
        }
        if (line.size() > static_cast<std::size_t>(MAX_TEXT_BYTES))
        {
            std::cout << "内容过长（最多 " << MAX_TEXT_BYTES << " 字节），请重新输入。\n";
            continue;
        }
        if (hasControlCharacter(line))
        {
            std::cout << "不能包含控制字符，请重新输入。\n";
            continue;
        }
        value = line;
        return true;
    }
}

// 读取 [low, high] 范围内的整数。
bool readIntInRange(const std::string &prompt, int low, int high, int &value)
{
    while (true)
    {
        std::string line;
        if (!readLine(prompt, line))
        {
            std::cout << "输入结束，操作取消。\n";
            return false;
        }
        line = trimText(line);

        int parsed = 0;
        if (!parseStrictInt(line, parsed))
        {
            std::cout << "请输入一个整数。\n";
            continue;
        }
        if (parsed < low || parsed > high)
        {
            std::cout << "请输入 " << low << "~" << high << " 之间的整数。\n";
            continue;
        }
        value = parsed;
        return true;
    }
}

// 修改任务时使用：直接回车保留当前整数。
bool readIntInRangeWithDefault(const std::string &prompt,
                               int low,
                               int high,
                               int current,
                               int &value)
{
    while (true)
    {
        std::string line;
        std::cout << prompt << "（当前：" << current << "；直接回车保持不变）: ";
        if (!std::getline(std::cin, line))
        {
            std::cout << "\n输入结束，操作取消。\n";
            return false;
        }
        line = trimText(line);
        if (line.empty())
        {
            value = current;
            return true;
        }

        int parsed = 0;
        if (!parseStrictInt(line, parsed))
        {
            std::cout << "请输入一个整数。\n";
            continue;
        }
        if (parsed < low || parsed > high)
        {
            std::cout << "请输入 " << low << "~" << high << " 之间的整数。\n";
            continue;
        }
        value = parsed;
        return true;
    }
}

// 读取日期；检查 YYYY-MM-DD 格式和日期是否真实存在，失败时循环重输。
bool readDate(const std::string &prompt, Date &date)
{
    while (true)
    {
        std::string line;
        if (!readLine(prompt, line))
        {
            std::cout << "输入结束，操作取消。\n";
            return false;
        }
        line = trimText(line);
        if (Date::parse(line, date))
        {
            return true;
        }
        std::cout << "日期无效，请按 YYYY-MM-DD 输入 1900~2100 年间的真实日期。\n";
    }
}

// 修改任务时使用：直接回车保留旧日期。
bool readDateWithDefault(const std::string &prompt, const Date &current, Date &date)
{
    while (true)
    {
        std::string line;
        std::cout << prompt << "（当前：" << current.toString()
                  << "；直接回车保持不变）: ";
        if (!std::getline(std::cin, line))
        {
            std::cout << "\n输入结束，操作取消。\n";
            return false;
        }
        line = trimText(line);
        if (line.empty())
        {
            date = current;
            return true;
        }
        if (Date::parse(line, date))
        {
            return true;
        }
        std::cout << "日期无效，请按 YYYY-MM-DD 输入真实日期。\n";
    }
}

// 询问是否确认；直接回车视为否。
bool askYesNo(const std::string &prompt)
{
    while (true)
    {
        std::string line;
        if (!readLine(prompt, line))
        {
            std::cout << "输入结束，操作取消。\n";
            return false;
        }
        line = trimText(line);
        if (line.empty() || line == "n" || line == "N" ||
            line == "no" || line == "NO")
        {
            return false;
        }
        if (line == "y" || line == "Y" || line == "yes" || line == "YES")
        {
            return true;
        }
        std::cout << "请输入 y 或 n。\n";
    }
}

// 三.保存与显示函数 

// 每次数据修改后调用，把最新任务列表写回 tasks.txt。
void persistData(const TaskManager &manager)
{
    std::string error;
    if (!manager.saveToFile(DATA_FILE, error))
    {
        std::cout << "  [警告] 自动保存失败：" << error << "\n";
    }
}

// 打印单条任务及其完成状态或优先级信息
void printTaskBlock(const TaskManager &manager, const Task &task)
{
    std::cout << "  [#" << task.id() << "] " << task.title() << "\n";
    std::cout << "      课程：" << task.course()
              << "  |  截止：" << task.deadline().toString()
              << "  |  预计：" << task.estimatedMinutes() << " 分钟"
              << "  |  重要程度：" << task.importance() << "/5\n";

    if (task.isCompleted())
    {
        std::cout << "      状态：已完成\n";
    }
    else
    {
        std::cout << "      状态：" << manager.deadlineStatus(task)
                  << "  |  紧急度：" << manager.priorityLevelText(task)
                  << "  |  优先级得分：" << manager.priorityScore(task) << "\n";
    }
}

// 打印任务列表
void printTaskList(const TaskManager &manager,
                   const std::vector<const Task *> &list,
                   const std::string &emptyMessage)
{
    if (list.empty())
    {
        std::cout << "  " << emptyMessage << "\n";
        return;
    }
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        printTaskBlock(manager, *list[i]);
        if (i + 1 < list.size())
        {
            std::cout << "  ------------------------------------------------\n";
        }
    }
    std::cout << "\n";
}

// 打印全部任务，按编号升序排列
void printAllTasks(const TaskManager &manager)
{
    std::vector<const Task *> all;
    const std::vector<Task> &tasks = manager.tasks();
    for (std::size_t i = 0; i < tasks.size(); ++i)
    {
        all.push_back(&tasks[i]);
    }
    std::sort(all.begin(), all.end(),
              [](const Task *left, const Task *right)
              {
                  return left->id() < right->id();
              });

    int completedCount = 0;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (all[i]->isCompleted())
        {
            ++completedCount;
        }
    }

    std::cout << "\n--- 全部任务（共 " << all.size() << " 条，已完成 "
              << completedCount << " 条，未完成 " << (all.size() - completedCount)
              << " 条）---\n";
    printTaskList(manager, all, "当前没有任何任务。");
}

// 打印未完成任务，按优先级从高到低排列
void printOpenTasks(const TaskManager &manager)
{
    std::vector<const Task *> unfinished = manager.unfinishedTasksByPriority();
    int totalMinutes = 0;
    for (std::size_t i = 0; i < unfinished.size(); ++i)
    {
        totalMinutes += unfinished[i]->estimatedMinutes();
    }

    std::cout << "\n--- 未完成任务（按优先级从高到低，共 " << unfinished.size()
              << " 项，预计共 " << totalMinutes << " 分钟）---\n";
    printTaskList(manager, unfinished, "没有未完成任务。");
}

// 打印已逾期的未完成任务，按优先级从高到低排列
void printOverdueTasks(const TaskManager &manager)
{
    std::vector<const Task *> overdue = manager.overdueTasksByPriority();
    std::cout << "\n--- 已逾期的未完成任务（按优先级从高到低，共 "
              << overdue.size() << " 项）---\n";
    printTaskList(manager, overdue, "没有已逾期的未完成任务。");
}

// 四.基础功能处理函数
// 添加流程函数
void handleAddTask(TaskManager &manager)
{
    std::cout << "\n--- 添加任务 ---\n";
    std::cout << "说明：新任务默认未完成，之后可在主菜单第 7 项切换完成状态。\n";

    Task task;
    std::string text;
    Date deadline;
    int minutes = 0;
    int importance = 0;

    if (!readRequiredText("任务标题：", text))
    {
        return;
    }
    task.setTitle(text);

    if (!readRequiredText("所属课程：", text))
    {
        return;
    }
    task.setCourse(text);

    if (!readDate("截止日期（YYYY-MM-DD）：", deadline))
    {
        return;
    }
    task.setDeadline(deadline);

    if (!readIntInRange("预计用时（分钟，1~1440）：", 1, MAX_DAILY_MINUTES, minutes))
    {
        return;
    }
    task.setEstimatedMinutes(minutes);

    if (!readIntInRange("重要程度（1~5，5 表示最重要）：", MIN_IMPORTANCE,
                        MAX_IMPORTANCE, importance))
    {
        return;
    }
    task.setImportance(importance);
    task.setCompleted(false);

    std::string error;
    int newId = manager.addTask(task, error);
    if (newId == 0)
    {
        std::cout << "添加失败：" << error << "\n";
        return;
    }

    std::cout << "添加成功，任务编号为 #" << newId << "。\n";
    const Task *added = manager.findTaskById(newId);
    if (added != 0)
    {
        printTaskBlock(manager, *added);
    }
    persistData(manager);
}

// 修改任务流程函数
void handleModifyTask(TaskManager &manager)
{
    std::cout << "\n--- 修改任务 ---\n";
    if (manager.tasks().empty())
    {
        std::cout << "当前没有任务，无法修改。\n";
        return;
    }

    int id = 0;
    if (!readIntInRange("要修改的任务编号（输入 0 取消）：", 0, 2147483647, id))
    {
        return;
    }
    if (id == 0)
    {
        return;
    }

    const Task *existing = manager.findTaskById(id);
    if (existing == 0)
    {
        std::cout << "找不到任务 #" << id << "。\n";
        return;
    }

    std::cout << "\n当前任务信息：\n";
    printTaskBlock(manager, *existing);
    std::cout << "\n下面逐项输入新值；直接回车表示保留原值。\n";
    std::cout << "提示：完成状态请用主菜单的“切换任务的完成状态”。\n\n";

    Task edited = *existing;
    std::string text;
    Date date;
    int number = 0;

    if (!readRequiredTextWithDefault("任务标题", edited.title(), text))
    {
        return;
    }
    edited.setTitle(text);

    if (!readRequiredTextWithDefault("所属课程", edited.course(), text))
    {
        return;
    }
    edited.setCourse(text);

    if (!readDateWithDefault("截止日期", edited.deadline(), date))
    {
        return;
    }
    edited.setDeadline(date);

    if (!readIntInRangeWithDefault("预计用时（分钟）", 1, MAX_DAILY_MINUTES,
                                   edited.estimatedMinutes(), number))
    {
        return;
    }
    edited.setEstimatedMinutes(number);

    if (!readIntInRangeWithDefault("重要程度（1~5）", MIN_IMPORTANCE,
                                   MAX_IMPORTANCE, edited.importance(), number))
    {
        return;
    }
    edited.setImportance(number);

    std::string error;
    if (!manager.updateTask(edited, error))
    {
        std::cout << "修改失败：" << error << "\n";
        return;
    }

    std::cout << "修改成功。\n";
    const Task *updated = manager.findTaskById(id);
    if (updated != 0)
    {
        printTaskBlock(manager, *updated);
    }
    persistData(manager);
}

// 删除任务流程函数
void handleDeleteTask(TaskManager &manager)
{
    std::cout << "\n--- 删除任务 ---\n";
    if (manager.tasks().empty())
    {
        std::cout << "当前没有任务，无法删除。\n";
        return;
    }

    int id = 0;
    if (!readIntInRange("要删除的任务编号（输入 0 取消）：", 0, 2147483647, id))
    {
        return;
    }
    if (id == 0)
    {
        return;
    }

    const Task *target = manager.findTaskById(id);
    if (target == 0)
    {
        std::cout << "找不到任务 #" << id << "。\n";
        return;
    }

    printTaskBlock(manager, *target);
    if (!askYesNo("确认删除任务 #" + std::to_string(id) + " ？(y/N): "))
    {
        std::cout << "已取消删除。\n";
        return;
    }

    std::string error;
    if (!manager.removeTask(id, error))
    {
        std::cout << "删除失败：" << error << "\n";
        return;
    }

    std::cout << "任务 #" << id << " 已删除。\n";
    persistData(manager);
}

// 切换任务完成状态流程函数
void handleToggleCompleted(TaskManager &manager)
{
    std::cout << "\n--- 切换任务完成状态 ---\n";
    if (manager.tasks().empty())
    {
        std::cout << "当前没有任务，无法操作。\n";
        return;
    }

    int id = 0;
    if (!readIntInRange("任务编号（输入 0 取消）：", 0, 2147483647, id))
    {
        return;
    }
    if (id == 0)
    {
        return;
    }

    const Task *target = manager.findTaskById(id);
    if (target == 0)
    {
        std::cout << "找不到任务 #" << id << "。\n";
        return;
    }

    bool newState = !target->isCompleted();
    std::string error;
    if (!manager.setCompleted(id, newState, error))
    {
        std::cout << "操作失败：" << error << "\n";
        return;
    }

    std::cout << "任务 #" << id << "（" << target->title() << "）已"
              << (newState ? "标记为“已完成”。\n" : "恢复为“未完成”。\n");
    persistData(manager);
}

// 写入文本文件
bool writeTextFile(const std::string &filename,
                   const std::string &content,
                   std::string &error)
{
    std::ofstream output(filename.c_str(), std::ios::out | std::ios::trunc);
    if (!output)
    {
        error = "无法写入文件 " + filename + "，请检查目录权限或文件是否被占用";
        return false;
    }
    output << content;
    if (!output.good())
    {
        error = "写入文件 " + filename + " 时发生错误";
        return false;
    }
    output.close();
    error = "";
    return true;
}

// 把一次排程结果拼成可读文本，同时用于屏幕显示和写入 schedule.txt。
std::string renderSchedule(const TaskManager &manager, const ScheduleResult &result)
{
    std::ostringstream output;
    output << "============================================================\n";
    output << "学习任务安排表\n";
    output << "参考日期：" << manager.today().toString() << "\n";
    output << "当天可用时间：" << result.availableMinutes << " 分钟\n";
    output << "已安排时间：" << result.usedMinutes << " 分钟\n";
    output << "剩余时间：" << result.remainingMinutes() << " 分钟\n";
    output << "排程规则：按优先级从高到低逐个尝试；放得下就排入，\n";
    output << "          放不下就记录原因，再继续尝试后面的任务。\n";
    output << "============================================================\n";

    output << "\n【已安排任务】\n";
    if (result.scheduled.empty())
    {
        output << "（无）\n";
    }
    else
    {
        for (std::size_t i = 0; i < result.scheduled.size(); ++i)
        {
            const ScheduleItem &item = result.scheduled[i];
            output << (i + 1) << ". [#" << item.taskId << "] " << item.title << "\n";
            output << "   课程：" << item.course
                   << " | 截止：" << item.deadline.toString()
                   << " | 预计：" << item.estimatedMinutes << " 分钟"
                   << " | 重要程度：" << item.importance << "/5";
            const Task *task = manager.findTaskById(item.taskId);
            if (task != 0 && !task->isCompleted())
            {
                output << " | 状态：" << manager.deadlineStatus(*task);
            }
            output << "\n";
        }
    }

    output << "\n【未安排任务】\n";
    if (result.unscheduled.empty())
    {
        output << "（无）\n";
    }
    else
    {
        for (std::size_t i = 0; i < result.unscheduled.size(); ++i)
        {
            const UnscheduledItem &item = result.unscheduled[i];
            output << (i + 1) << ". [#" << item.taskId << "] " << item.title << "\n";
            output << "   原因：" << item.reason << "\n";
        }
    }

    output << "\n【小计】已安排 " << result.scheduled.size() << " 项，未安排 "
           << result.unscheduled.size() << " 项；已用 " << result.usedMinutes
           << " 分钟，未超过可用时间 " << result.availableMinutes << " 分钟。\n";
    return output.str();
}

// 生成学习安排流程函数
void handleGenerateSchedule(const TaskManager &manager)
{
    std::cout << "\n--- 生成今日学习安排 ---\n";
    if (manager.unfinishedTasksByPriority().empty())
    {
        std::cout << "没有未完成任务，无需生成安排。\n";
        return;
    }

    int availableMinutes = 0;
    if (!readIntInRange("当天可用时间（分钟，0~1440；0 表示没有空余时间）：",
                        0, MAX_DAILY_MINUTES, availableMinutes))
    {
        return;
    }

    ScheduleResult result = manager.buildSchedule(availableMinutes);
    std::string planText = renderSchedule(manager, result);
    std::cout << "\n" << planText;

    std::string error;
    if (!writeTextFile(PLAN_FILE, planText, error))
    {
        std::cout << "\n[警告] 安排结果保存失败：" << error << "\n";
    }
    else
    {
        std::cout << "\n安排结果已保存到 " << PLAN_FILE << "。\n";
    }
}

// 查看上次保存的安排流程函数
void handleViewSavedPlan()
{
    std::cout << "\n--- 上次保存的安排 ---\n";
    std::ifstream input(PLAN_FILE);
    if (!input)
    {
        std::cout << "尚未找到 " << PLAN_FILE
                  << "，请先使用“生成今日学习安排”。\n";
        return;
    }

    std::string line;
    bool hasContent = false;
    while (std::getline(input, line))
    {
        hasContent = true;
        std::cout << line << "\n";
    }
    if (!hasContent)
    {
        std::cout << "（安排文件为空）\n";
    }
}

// 学习统计流程函数
void handleStatistics(const TaskManager &manager)
{
    std::cout << "\n--- 学习统计 ---\n";
    const std::vector<Task> &tasks = manager.tasks();
    if (tasks.empty())
    {
        std::cout << "当前没有任何任务，无法统计。\n";
        return;
    }

    int total = 0;
    int completed = 0;
    int unfinished = 0;
    int overdue = 0;
    int unfinishedMinutes = 0;

    for (std::size_t i = 0; i < tasks.size(); ++i)
    {
        const Task &task = tasks[i];
        ++total;
        if (task.isCompleted())
        {
            ++completed;
        }
        else
        {
            ++unfinished;
            unfinishedMinutes += task.estimatedMinutes();
            if (manager.isOverdue(task))
            {
                ++overdue;
            }
        }
    }

    double completionRate = 100.0 * completed / total;

    std::cout << "任务总数：" << total
              << "    已完成：" << completed
              << "    未完成：" << unfinished << "\n";
    std::cout << "完成比例：" << std::fixed << std::setprecision(1)
              << completionRate << "%\n";
    std::cout << "未完成且已逾期：" << overdue << " 项\n";
    std::cout << "未完成任务预计总用时：" << unfinishedMinutes << " 分钟\n";
}

// 五.菜单与入口函数
// 打印主菜单
void printMenu(const TaskManager &manager)
{
    int unfinished = 0;
    int overdue = 0;
    const std::vector<Task> &tasks = manager.tasks();
    for (std::size_t i = 0; i < tasks.size(); ++i)
    {
        if (!tasks[i].isCompleted())
        {
            ++unfinished;
            if (manager.isOverdue(tasks[i]))
            {
                ++overdue;
            }
        }
    }

    std::cout << "\n============================================================\n";
    std::cout << "                 学习任务安排系统（基础版）\n";
    std::cout << "------------------------------------------------------------\n";
    std::cout << "参考日期：" << manager.today().toString()
              << "    任务总数：" << tasks.size()
              << "    未完成：" << unfinished
              << "    逾期：" << overdue << "\n";
    std::cout << "数据文件：" << DATA_FILE << "    安排文件：" << PLAN_FILE << "\n";
    std::cout << "------------------------------------------------------------\n";
    std::cout << "  1. 添加任务\n";
    std::cout << "  2. 查看全部任务\n";
    std::cout << "  3. 查询未完成任务（按优先级）\n";
    std::cout << "  4. 查询已逾期的未完成任务\n";
    std::cout << "  5. 修改任务\n";
    std::cout << "  6. 删除任务\n";
    std::cout << "  7. 切换任务的完成状态\n";
    std::cout << "  8. 生成今日学习安排\n";
    std::cout << "  9. 查看上次保存的安排\n";
    std::cout << " 10. 学习统计\n";
    std::cout << " 11. 保存数据\n";
    std::cout << "  0. 退出\n";
    std::cout << "------------------------------------------------------------\n";
}

// 手动保存数据流程函数
bool saveDataManually(const TaskManager &manager)
{
    std::string error;
    if (!manager.saveToFile(DATA_FILE, error))
    {
        std::cout << "保存失败：" << error << "\n";
        return false;
    }
    std::cout << "已保存 " << manager.tasks().size() << " 条任务到 " << DATA_FILE << "。\n";
    return true;
}

} // namespace

// 六.main：显示菜单并分发功能

int main()
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    // 参考日期使用系统当前日期。
    TaskManager manager;

    std::vector<std::string> loadMessages;
    bool opened = manager.loadFromFile(DATA_FILE, loadMessages);
    for (std::size_t i = 0; i < loadMessages.size(); ++i)
    {
        std::cout << loadMessages[i] << "\n";
    }
    // 如果文件不存在或为空，loadMessages 可能为空，但 opened 为 false。
    if (opened)
    {
        std::cout << "已读取数据文件 " << DATA_FILE << "，当前共有 "
                  << manager.tasks().size() << " 条任务。\n";
        if (!loadMessages.empty())
        {
            std::cout << "提示：加载过程中有警告；后续保存会以当前内存中的任务为准，"
                      << "建议先备份原始数据文件。\n";
        }
    }
    else
    {
        std::cout << "当前任务列表为空。\n";
    }

    // 无限循环：显示菜单、读取用户选择、调用对应功能
    while (true)
    {
        printMenu(manager);

        int choice = 0;
        if (!readIntInRange("请选择功能（0~11）：", 0, 11, choice))
        {
            std::cout << "输入结束，程序退出。\n";
            break;
        }

        if (choice == 0)
        {
            std::cout << "已退出。数据会在每次修改后自动保存到 " << DATA_FILE << "。\n";
            break;
        }

        switch (choice)
        {
        case 1:
            handleAddTask(manager);
            break;
        case 2:
            printAllTasks(manager);
            break;
        case 3:
            printOpenTasks(manager);
            break;
        case 4:
            printOverdueTasks(manager);
            break;
        case 5:
            handleModifyTask(manager);
            break;
        case 6:
            handleDeleteTask(manager);
            break;
        case 7:
            handleToggleCompleted(manager);
            break;
        case 8:
            handleGenerateSchedule(manager);
            break;
        case 9:
            handleViewSavedPlan();
            break;
        case 10:
            handleStatistics(manager);
            break;
        case 11:
            saveDataManually(manager);
            break;
        default:
            std::cout << "无效的功能编号。\n";
            break;
        }
    }

    return 0;
}
