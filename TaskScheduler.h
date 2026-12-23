#ifndef BASIC_TASK_SCHEDULER_H
#define BASIC_TASK_SCHEDULER_H

/*  学习任务安排系统 —— 头文件
 *  这是选题 01 学习任务安排系统的源代码，所具有的功能有：
 *    任务增删改查、完成状态、未完成/逾期查询、
 *    优先级排序、按当天可用时间生成安排、保存安排结果、
 *    简单统计。
 *
 *  三个文件的分工：
 *    TaskScheduler.h    数据结构与接口声明（本文件）
 *    TaskScheduler.cpp  数据读写、校验、排序、排程等实现
 *    main.cpp           控制台菜单、输入校验、结果显示
 *
 *  编译环境：C++14 MSVC x64 编译。
 */

#include <string>
#include <vector>

#if defined(_MSC_VER)
#pragma execution_character_set("utf-8")
#endif

// 用到的常量

const int MIN_IMPORTANCE = 1;        // 重要程度最小值
const int MAX_IMPORTANCE = 5;        // 重要程度最大值
const int NEAR_DEADLINE_DAYS = 3;    // “临近截止”的判定天数
const int MAX_DAILY_MINUTES = 1440;  // 一天最多 24 小时，即1440分钟
const int MIN_YEAR = 1900;           // 所处理的年份范围
const int MAX_YEAR = 2100;
const int MAX_TEXT_BYTES = 200;      // 标题/课程名的最大字节数

/*
 * 优先级规则（与 TaskManager::priorityScore 对应）：
 *   1.根据截止日期确定紧急等级
 *       已逾期        -> 4
 *       今天截止      -> 3
 *       3 天内截止    -> 2
 *       其他          -> 1
 *   2.priorityScore = 紧急等级 * 100 + 重要程度。
 *   3.得分相同时依次比较：截止日期更早、预计用时更短、任务编号更小。
 */

// 一、Date 类：处理年、月、日，负责日期合法性判断与天数差计算

class Date
{
public:
    Date();                                      // 默认 2026-12-25
    Date(int year, int month, int day);          // 按给定的年月日构造

    // 判断年月日是否为 1900~2100 年间真实存在的日期。
    static bool isValid(int year, int month, int day);

    int year() const;
    int month() const;
    int day() const;

    // 把 "YYYY-MM-DD" 解析为 Date；格式或日期非法返回 false。
    static bool parse(const std::string &text, Date &result);

    // 取本机系统当前日期。
    static Date currentDate();

    // 转成 "YYYY-MM-DD" 文本。
    std::string toString() const;

    // 给日期一个单调递增的整数编号，用于比较和计算天数差。
    long long dayNumber() const;

    // 返回 other - this 的天数差：正数表示 other 在之后，负数表示之前。
    int daysUntil(const Date &other) const;

    // 重载运算符，用于比较两个日期的先后顺序或是否相等。
    bool operator<(const Date &other) const;
    bool operator==(const Date &other) const;
    bool operator!=(const Date &other) const;

private:
    int year_;
    int month_;
    int day_;
};

/*  二、Task 类：一条学习任务
 *   一条任务所涵盖的字段：
 *   id：任务编号（由系统分配，删除后不重用）
 *   title：任务名称
 *   course：所属课程
 *   deadline：截止日期
 *   estimatedMinutes：预计用时（分钟）
 *   importance：重要程度（1~5，5 最高）
 *   completed：是否已完成
 */
class Task
{
public:
    Task();
    Task(int id,
         const std::string &title,
         const std::string &course,
         const Date &deadline,
         int estimatedMinutes,
         int importance,
         bool completed = false);

    // 数据成员的读写成员函数。
    int id() const;
    void setId(int id);

    const std::string &title() const;
    void setTitle(const std::string &title);

    const std::string &course() const;
    void setCourse(const std::string &course);

    const Date &deadline() const;
    void setDeadline(const Date &deadline);

    int estimatedMinutes() const;
    void setEstimatedMinutes(int minutes);

    int importance() const;
    void setImportance(int importance);

    bool isCompleted() const;
    void setCompleted(bool completed);

private:
    int id_;
    std::string title_;
    std::string course_;
    Date deadline_;
    int estimatedMinutes_;
    int importance_;
    bool completed_;
};

 
// 三、排程结果结构体

// 已排入当天计划的一项任务。
struct ScheduleItem
{
    int taskId;
    std::string title;
    std::string course;
    Date deadline;
    int estimatedMinutes;
    int importance;
};

// 未排入当天计划的任务及原因
struct UnscheduledItem
{
    int taskId;
    std::string title;
    std::string reason;
};

// 一次“生成今日学习安排”的结果
struct ScheduleResult
{
    std::vector<ScheduleItem> scheduled;       // 已安排任务
    std::vector<UnscheduledItem> unscheduled;  // 未安排任务及原因
    int availableMinutes;                      // 当天可用时间
    int usedMinutes;                           // 已安排任务总用时

    int remainingMinutes() const
    {
        return availableMinutes - usedMinutes;
    }
};

/* 四、TaskManager 类：任务管理器
 * 负责：
 *   1. 保存任务集合、参考日期（默认系统当前日期）和下一个编号
 *   2. 读写数据文件 tasks.txt
 *   3. 任务的增、删、改、完成状态切换、查询
 *   4. 计算优先级并生成当天的学习安排
 */
class TaskManager
{
public:
    TaskManager();                               // 参考日期取系统当前日期
    explicit TaskManager(const Date &referenceDate); // 指定参考日期，便于测试和演示

    // 参考日期访问器，默认是系统当前日期。
    const Date &today() const;

    // 任务集合访问器。
    const std::vector<Task> &tasks() const;

    // 根据编号查找任务，返回指针（只读），找不到返回 0。
    const Task *findTaskById(int id) const;

    // 下一个可用编号（>=1），删除任务后不重用。
    int nextId() const;

    // 读取数据文件。true 表示文件成功打开（可能仍跳过个别坏行）；
    // false 表示无法打开（例如文件不存在）。messages 收集警告信息。
    bool loadFromFile(const std::string &filename, std::vector<std::string> &messages);

    // 保存数据文件。成功返回 true，失败时 error 给出原因。
    bool saveToFile(const std::string &filename, std::string &error) const;

    // 添加任务，成功返回新编号（>=1），失败返回 0。
    int addTask(const Task &newTask, std::string &error);

    // 用 updated 的全部字段更新同编号任务。
    bool updateTask(const Task &updated, std::string &error);

    // 删除任务（删除后编号不重用）。
    bool removeTask(int id, std::string &error);

    // 设置完成状态。
    bool setCompleted(int id, bool completed, std::string &error);

    // 是否逾期：未完成 且 截止日期早于参考日期。
    bool isOverdue(const Task &task) const;

    // 距离截止还有多少天：负数表示已逾期，0 表示今天截止。
    int daysUntilDeadline(const Task &task) const;

    // 按规则计算优先级得分：紧急等级 * 100 + 重要程度。
    int priorityScore(const Task &task) const;

    // a 是否比 b 更优先。
    bool higherPriority(const Task &a, const Task &b) const;

    // 截止状态文字，例如“已逾期 2 天”“今天截止”。
    std::string deadlineStatus(const Task &task) const;

    // 紧急程度文字：“逾期”“今天截止”“临近截止”“普通”。
    std::string priorityLevelText(const Task &task) const;

    // 所有未完成任务，按优先级从高到低排序。
    std::vector<const Task *> unfinishedTasksByPriority() const;

    // 所有未完成且已逾期的任务，按优先级从高到低排序。
    std::vector<const Task *> overdueTasksByPriority() const;

    // 根据当天可用分钟数生成学习安排。
    // 规则：按优先级从高到低逐个尝试；
    // 放得下就排入；放不下就记录原因，再试后面的任务。
    ScheduleResult buildSchedule(int availableMinutes) const;

private:
    int findTaskIndex(int id) const;

    // 校验一条任务本身各字段是否合法（不检查编号，也不查重）。
    bool validateTaskFields(const Task &task, std::string &error) const;

    // 是否与已有任务内容重复：标题、课程、截止日期均相同。
    // ignoreId 用于修改任务时排除自身。
    bool hasDuplicate(const Task &task, int ignoreId) const;

    // 按优先级排序（只排指针数组，不修改原任务）
    std::vector<const Task *> sortByPriority(std::vector<const Task *> tasks) const;

    std::vector<Task> tasks_;
    Date today_;
    int nextId_;
};

#endif // BASIC_TASK_SCHEDULER_H
