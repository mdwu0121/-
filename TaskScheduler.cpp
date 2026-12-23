#include "TaskScheduler.h"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>

/*  学习任务安排系统 —— 核心实现
 *  本文件为相关函数和类的实现：
 *    1. Date：日期的解析、表示与天数差
 *    2. Task：一条任务的字段
 *    3. TaskManager：数据文件读写、增删改查、完成状态
 *    4. 优先级计算与排序
 *    5. 按当天可用时间生成任务清单及未安排原因
 */

namespace
{
// 一.内部工具函数

// 数据文件中保存“下一个可用编号”的注释元数据前缀。
const std::string NEXT_ID_PREFIX = "# nextId=";

// 去掉字符串首尾的空格、制表符、回车和换行
std::string trim(const std::string &text)
{
    const std::string whiteSpace = " \t\r\n";
    std::size_t begin = text.find_first_not_of(whiteSpace);
    if (begin == std::string::npos)
    {
        return "";
    } // 防止输入的全部是空白字符
    std::size_t end = text.find_last_not_of(whiteSpace);
    return text.substr(begin, end - begin + 1); // 仅保留非空白字符
}

// 按指定分隔符切分字符串，保留空字段，例如 split("1||abc", '|') 得到 3 段
std::vector<std::string> split(const std::string &text, char delimiter)
{
    std::vector<std::string> result;
    std::size_t start = 0;
    while (true)
    {
        std::size_t position = text.find(delimiter, start);
        if (position == std::string::npos)
        {
            result.push_back(text.substr(start));
            break;
        }
        result.push_back(text.substr(start, position - start));
        start = position + 1;
    }
    return result;
}

// 严格解析整数：整个 text 必须恰好是一个整数
bool parseInt(const std::string &text, int &value)
{
    if (text.empty()) // 检查空串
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

// 判断ASCII码数字字符
bool isAsciiDigit(char ch)
{
    return ch >= '0' && ch <= '9';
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

// 把 Task 转成排程结果里的展示项
ScheduleItem makeScheduleItem(const Task &task)
{
    ScheduleItem item;
    item.taskId = task.id();
    item.title = task.title();
    item.course = task.course();
    item.deadline = task.deadline();
    item.estimatedMinutes = task.estimatedMinutes();
    item.importance = task.importance();
    return item;
}
} // namespace

// 二.Date 的实现

Date::Date() : year_(2026), month_(12), day_(25)
{
}

Date::Date(int year, int month, int day) : year_(year), month_(month), day_(day)
{
}

int Date::year() const
{
    return year_;
}

int Date::month() const
{
    return month_;
}

int Date::day() const
{
    return day_;
}

bool Date::isValid(int year, int month, int day)
{
    if (year < MIN_YEAR || year > MAX_YEAR || month < 1 || month > 12)
    {
        return false;
    }

    int daysInMonth[] = {31, 28, 31, 30, 31, 30,
                         31, 31, 30, 31, 30, 31};
    int limit = daysInMonth[month - 1];
    bool leapYear = (year % 400 == 0) || (year % 4 == 0 && year % 100 != 0);
    if (month == 2 && leapYear)
    {
        limit = 29;
    }
    return day >= 1 && day <= limit;
}

bool Date::parse(const std::string &text, Date &result)
{
    // 第一步：只接受 10 位、形如 YYYY-MM-DD 的文本
    if (text.size() != 10 || text[4] != '-' || text[7] != '-')
    {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (i == 4 || i == 7)
        {
            continue;
        }
        if (!isAsciiDigit(text[i]))
        {
            return false;
        }
    }

    int year = (text[0] - '0') * 1000 + (text[1] - '0') * 100 +
               (text[2] - '0') * 10 + (text[3] - '0');
    int month = (text[5] - '0') * 10 + (text[6] - '0');
    int day = (text[8] - '0') * 10 + (text[9] - '0');

    // 第二步：检查年月日是否为真实存在的日期
    if (!Date::isValid(year, month, day))
    {
        return false;
    }

    result = Date(year, month, day);
    return true;
}

Date Date::currentDate()
{
    std::time_t now = std::time(0);
    if (now == static_cast<std::time_t>(-1))
    {
        return Date();
    }

#ifdef _WIN32
    std::tm localTime;
    if (localtime_s(&localTime, &now) != 0)
    {
        return Date();
    }
#else
    std::tm *localResult = std::localtime(&now);
    if (localResult == 0)
    {
        return Date();
    }
    std::tm localTime = *localResult;
#endif
    return Date(localTime.tm_year + 1900, localTime.tm_mon + 1, localTime.tm_mday);
}

std::string Date::toString() const
{
    std::ostringstream output;
    output.fill('0');
    output.width(4);
    output << year_ << '-';
    output.width(2);
    output << month_ << '-';
    output.width(2);
    output << day_;
    return output.str();
}

long long Date::dayNumber() const
{
    /*
     * 给每个日期一个递增的整数编号，只用于同一天比较和求差。
     * 把 1、2 月看作上一年的 13、14 月，然后按 365 天/年累加，
     * 再加上闰年修正、本月之前的天数和日。
     */
    long long year = year_;
    long long month = month_;
    if (month <= 2)
    {
        --year;
        month += 12;
    }
    return 365LL * year + year / 4 - year / 100 + year / 400 +
           (153LL * (month - 3) + 2) / 5 + day_;
}

int Date::daysUntil(const Date &other) const
{
    long long difference = other.dayNumber() - dayNumber();
    return static_cast<int>(difference);
}

bool Date::operator<(const Date &other) const
{
    return dayNumber() < other.dayNumber();
}

bool Date::operator==(const Date &other) const
{
    return year_ == other.year_ && month_ == other.month_ && day_ == other.day_;
}

bool Date::operator!=(const Date &other) const
{
    return !(*this == other);
}

// 三.Task 的实现
 
Task::Task()
    : id_(0), title_(""), course_(""), deadline_(), estimatedMinutes_(0),
      importance_(3), completed_(false)
{
}

Task::Task(int id,
           const std::string &title,
           const std::string &course,
           const Date &deadline,
           int estimatedMinutes,
           int importance,
           bool completed)
    : id_(id), title_(title), course_(course), deadline_(deadline),
      estimatedMinutes_(estimatedMinutes), importance_(importance),
      completed_(completed)
{
}

int Task::id() const
{
    return id_;
}

void Task::setId(int id)
{
    id_ = id;
}

const std::string &Task::title() const
{
    return title_;
}

void Task::setTitle(const std::string &title)
{
    title_ = title;
}

const std::string &Task::course() const
{
    return course_;
}

void Task::setCourse(const std::string &course)
{
    course_ = course;
}

const Date &Task::deadline() const
{
    return deadline_;
}

void Task::setDeadline(const Date &deadline)
{
    deadline_ = deadline;
}

int Task::estimatedMinutes() const
{
    return estimatedMinutes_;
}

void Task::setEstimatedMinutes(int minutes)
{
    estimatedMinutes_ = minutes;
}

int Task::importance() const
{
    return importance_;
}

void Task::setImportance(int importance)
{
    importance_ = importance;
}

bool Task::isCompleted() const
{
    return completed_;
}

void Task::setCompleted(bool completed)
{
    completed_ = completed;
}

// 四.TaskManager 的实现

TaskManager::TaskManager() : today_(Date::currentDate()), nextId_(1)
{
}

TaskManager::TaskManager(const Date &referenceDate) : today_(referenceDate), nextId_(1)
{
}

const Date &TaskManager::today() const
{
    return today_;
}

const std::vector<Task> &TaskManager::tasks() const
{
    return tasks_;
}

int TaskManager::nextId() const
{
    return nextId_;
}

const Task *TaskManager::findTaskById(int id) const
{
    for (std::size_t i = 0; i < tasks_.size(); ++i)
    {
        if (tasks_[i].id() == id)
        {
            return &tasks_[i];
        }
    }
    return 0;
}

int TaskManager::findTaskIndex(int id) const
{
    for (std::size_t i = 0; i < tasks_.size(); ++i)
    {
        if (tasks_[i].id() == id)
        {
            return static_cast<int>(i);
        }
    }
    return -1; // 遍历完没有匹配项返回-1
}

bool TaskManager::validateTaskFields(const Task &task, std::string &error) const
{
    const std::string title = trim(task.title());
    const std::string course = trim(task.course());

    if (title.empty())
    {
        error = "任务标题不能为空";
        return false;
    }
    if (title.size() > static_cast<std::size_t>(MAX_TEXT_BYTES))
    {
        error = "任务标题过长（最多 " + std::to_string(MAX_TEXT_BYTES) + " 字节）";
        return false;
    }
    if (title.find('|') != std::string::npos || hasControlCharacter(title))
    {
        error = "任务标题不能包含竖线“|”或控制字符";
        return false;
    }
    if (course.empty())
    {
        error = "所属课程不能为空";
        return false;
    }
    if (course.size() > static_cast<std::size_t>(MAX_TEXT_BYTES))
    {
        error = "所属课程过长（最多 " + std::to_string(MAX_TEXT_BYTES) + " 字节）";
        return false;
    }
    if (course.find('|') != std::string::npos || hasControlCharacter(course))
    {
        error = "所属课程不能包含竖线“|”或控制字符";
        return false;
    }

    const Date &deadline = task.deadline();
    if (!Date::isValid(deadline.year(), deadline.month(), deadline.day()))
    {
        error = "截止日期不是有效日期（应为 1900~2100 年间的真实日期）";
        return false;
    }
    if (task.estimatedMinutes() < 1 || task.estimatedMinutes() > MAX_DAILY_MINUTES)
    {
        error = "预计用时应为 1~" + std::to_string(MAX_DAILY_MINUTES) + " 分钟的整数";
        return false;
    }
    if (task.importance() < MIN_IMPORTANCE || task.importance() > MAX_IMPORTANCE)
    {
        error = "重要程度应为 " + std::to_string(MIN_IMPORTANCE) + "~" +
                std::to_string(MAX_IMPORTANCE) + " 的整数";
        return false;
    }
    return true;
}

bool TaskManager::hasDuplicate(const Task &task, int ignoreId) const
{
    for (std::size_t i = 0; i < tasks_.size(); ++i)
    {
        const Task &existing = tasks_[i];
        if (existing.id() == ignoreId)
        {
            continue;
        }
        if (existing.title() == task.title() &&
            existing.course() == task.course() &&
            existing.deadline() == task.deadline())
        {
            return true;
        }
    }
    return false;
}

int TaskManager::addTask(const Task &newTask, std::string &error)
{
    Task task = newTask;
    error.clear();
    task.setTitle(trim(task.title()));
    task.setCourse(trim(task.course()));

    if (!validateTaskFields(task, error))
    {
        return 0;
    }
    if (hasDuplicate(task, -1))
    {
        error = "已存在标题、课程和截止日期均相同的任务，不能重复添加";
        return 0;
    }
    if (nextId_ <= 0 || nextId_ == std::numeric_limits<int>::max())
    {
        error = "任务编号已用完，无法继续添加";
        return 0;
    }

    task.setId(nextId_);
    tasks_.push_back(task);
    ++nextId_;
    return task.id();
}

bool TaskManager::updateTask(const Task &updated, std::string &error)
{
    error.clear();
    Task task = updated;
    task.setTitle(trim(task.title()));
    task.setCourse(trim(task.course()));

    int index = findTaskIndex(task.id());
    if (index < 0)
    {
        error = "找不到任务 #" + std::to_string(task.id());
        return false;
    }
    if (!validateTaskFields(task, error))
    {
        return false;
    }
    if (hasDuplicate(task, task.id()))
    {
        error = "已存在标题、课程和截止日期均相同的任务，不能修改为重复记录";
        return false;
    }

    tasks_[index] = task;
    error.clear();
    return true;
}

bool TaskManager::removeTask(int id, std::string &error)
{
    error.clear();
    int index = findTaskIndex(id);
    if (index < 0)
    {
        error = "找不到任务 #" + std::to_string(id);
        return false;
    }

    tasks_.erase(tasks_.begin() + index);
    return true;
}

bool TaskManager::setCompleted(int id, bool completed, std::string &error)
{
    error.clear();
    int index = findTaskIndex(id);
    if (index < 0)
    {
        error = "找不到任务 #" + std::to_string(id);
        return false;
    }
    tasks_[index].setCompleted(completed);
    return true;
}

bool TaskManager::isOverdue(const Task &task) const
{
    return !task.isCompleted() && task.deadline() < today_;
}

int TaskManager::daysUntilDeadline(const Task &task) const
{
    return today_.daysUntil(task.deadline());
}

int TaskManager::priorityScore(const Task &task) const
{
    // 第一步：根据截止日期确定紧急等级
    int days = daysUntilDeadline(task);
    int urgency = 1;                   // 普通（包含更远的未来任务）
    if (days < 0)
    {
        urgency = 4;                   // 已逾期
    }
    else if (days == 0)
    {
        urgency = 3;                   // 今天截止
    }
    else if (days <= NEAR_DEADLINE_DAYS)
    {
        urgency = 2;                   // 3 天内截止（临近）
    }

    // 第二步：结合重要程度。100 的权重让紧急等级优先，
    // 同一紧急等级内再由重要程度决定先后。
    return urgency * 100 + task.importance();
}

bool TaskManager::higherPriority(const Task &a, const Task &b) const
{
    int scoreA = priorityScore(a);
    int scoreB = priorityScore(b);
    if (scoreA != scoreB)
    {
        return scoreA > scoreB;
    }
    if (a.deadline() != b.deadline())
    {
        return a.deadline() < b.deadline();              // 截止更早的优先
    }
    if (a.estimatedMinutes() != b.estimatedMinutes())
    {
        return a.estimatedMinutes() < b.estimatedMinutes(); // 同样紧急时短任务优先
    }
    return a.id() < b.id();                              // 最后按编号稳定排序
}

std::string TaskManager::deadlineStatus(const Task &task) const
{
    if (task.isCompleted())
    {
        return "已完成";
    }
    int days = daysUntilDeadline(task);
    if (days < 0)
    {
        return "已逾期 " + std::to_string(-days) + " 天";
    }
    if (days == 0)
    {
        return "今天截止";
    }
    if (days <= NEAR_DEADLINE_DAYS)
    {
        return std::to_string(days) + " 天后截止（临近）";
    }
    return std::to_string(days) + " 天后截止";
}

std::string TaskManager::priorityLevelText(const Task &task) const
{
    if (task.isCompleted())
    {
        return "已完成";
    }
    int days = daysUntilDeadline(task);
    if (days < 0)
    {
        return "逾期";
    }
    if (days == 0)
    {
        return "今天截止";
    }
    if (days <= NEAR_DEADLINE_DAYS)
    {
        return "临近截止";
    }
    return "普通";
}

std::vector<const Task *> TaskManager::sortByPriority(std::vector<const Task *> tasks) const
{
    std::sort(tasks.begin(), tasks.end(),
              [this](const Task *left, const Task *right)
              {
                  return higherPriority(*left, *right);
              });
    return tasks;
}

std::vector<const Task *> TaskManager::unfinishedTasksByPriority() const
{
    std::vector<const Task *> unfinished;
    for (std::size_t i = 0; i < tasks_.size(); ++i)
    {
        if (!tasks_[i].isCompleted())
        {
            unfinished.push_back(&tasks_[i]);
        }
    }
    return sortByPriority(unfinished);
}

std::vector<const Task *> TaskManager::overdueTasksByPriority() const
{
    std::vector<const Task *> overdue;
    for (std::size_t i = 0; i < tasks_.size(); ++i)
    {
        if (isOverdue(tasks_[i]))
        {
            overdue.push_back(&tasks_[i]);
        }
    }
    return sortByPriority(overdue);
}

// 五.数据文件读写函数的实现

bool TaskManager::loadFromFile(const std::string &filename,
                               std::vector<std::string> &messages)
{
    std::ifstream input(filename.c_str());
    if (!input)
    {
        messages.push_back("无法打开数据文件 " + filename +
                           "。程序将从空任务列表开始，添加任务时会自动创建该文件。");
        return false;
    }

    std::vector<Task> loaded;
    std::set<int> usedIds;
    std::string line;
    int lineNumber = 0;
    int savedNextId = 0;

    while (std::getline(input, line))
    {
        ++lineNumber;

        // 去掉 UTF-8 BOM
        if (lineNumber == 1 && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF)
        {
            line.erase(0, 3);
        }

        // 去掉首尾空白字符，跳过空行和注释行
        line = trim(line);
        if (line.empty() || line[0] == '#')
        {
            // “# nextId=数字”是程序保存的编号状态，用来保证重启后
            // 已经删除的最大编号也不会被再次分配。旧数据没有此行时，
            // 下面会按现有最大编号加一推算。
            if (line.compare(0, NEXT_ID_PREFIX.size(), NEXT_ID_PREFIX) == 0)
            {
                int value = 0;
                if (parseInt(line.substr(NEXT_ID_PREFIX.size()), value) &&
                    value > 0)
                {
                    savedNextId = value;
                }
                else
                {
                    messages.push_back("第 " + std::to_string(lineNumber) +
                                       " 行：nextId 元数据无效，已忽略。");
                }
            }
            continue; // 空行、注释行
        }

        // 按竖线切分为 7 个字段
        std::vector<std::string> fields = split(line, '|');
        if (fields.size() != 7)
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：应有 7 个字段，实际有 " +
                               std::to_string(fields.size()) + " 个字段，已跳过。");
            continue;
        }

        // 去掉每个字段的首尾空白字符
        for (std::size_t i = 0; i < fields.size(); ++i)
        {
            fields[i] = trim(fields[i]);
        }

        // 解析并检查任务编号为正整数
        int id = 0;
        if (!parseInt(fields[0], id) || id <= 0 ||
            id == std::numeric_limits<int>::max())
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：任务编号无效，已跳过。");
            continue;
        }

        // 解析截止日期：既检查 YYYY-MM-DD 格式，也检查日期真实存在
        Date deadline;
        if (!Date::parse(fields[3], deadline))
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：截止日期无效，已跳过。");
            continue;
        }

        // 解析预计用时为整数
        int minutes = 0;
        if (!parseInt(fields[4], minutes))
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：预计用时不是整数，已跳过。");
            continue;
        }

        // 解析重要程度为整数
        int importance = 0;
        if (!parseInt(fields[5], importance))
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：重要程度不是整数，已跳过。");
            continue;
        }

        // 检查完成状态为 0 或 1
        if (fields[6] != "0" && fields[6] != "1")
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：完成状态只能是 0 或 1，已跳过。");
            continue;
        }

        // 构造 Task 对象并逐字段赋值
        Task task;
        task.setId(id);
        task.setTitle(fields[1]);
        task.setCourse(fields[2]);
        task.setDeadline(deadline);
        task.setEstimatedMinutes(minutes);
        task.setImportance(importance);
        task.setCompleted(fields[6] == "1");

        // 检查字段取值范围、标题和课程、日期等是否合法。
        std::string fieldError;
        if (!validateTaskFields(task, fieldError))
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：" + fieldError + "，已跳过。");
            continue;
        }

        if (usedIds.find(id) != usedIds.end())
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：任务编号 #" + std::to_string(id) +
                               " 重复，已跳过。");
            continue;
        }

        // 编号不同但标题、课程、截止日期都相同的行属于重复记录。
        bool repeated = false;
        for (std::size_t i = 0; i < loaded.size(); ++i)
        {
            if (loaded[i].title() == task.title() &&
                loaded[i].course() == task.course() &&
                loaded[i].deadline() == task.deadline())
            {
                repeated = true;
                break;
            }
        }
        if (repeated)
        {
            messages.push_back("第 " + std::to_string(lineNumber) +
                               " 行：与前面的任务内容重复，已跳过。");
            continue;
        }

        loaded.push_back(task);
        usedIds.insert(id);
    }

    // 只有成功读到文件后才替换当前内存数据
    tasks_.swap(loaded);
    nextId_ = 1;
    for (std::size_t i = 0; i < tasks_.size(); ++i)
    {
        if (tasks_[i].id() >= nextId_)
        {
            nextId_ = tasks_[i].id() + 1;
        }
    }
    if (savedNextId > nextId_)
    {
        nextId_ = savedNextId;
    }

    return true;
}

bool TaskManager::saveToFile(const std::string &filename, std::string &error) const
{
    error.clear();
    std::ofstream output(filename.c_str(), std::ios::out | std::ios::trunc);
    if (!output)
    {
        error = "无法写入数据文件 " + filename + "，请检查目录是否可写、文件是否被占用";
        return false;
    }

    output << "# 学习任务数据文件\n";
    output << "# 每行一条任务，格式：\n";
    output << "# id|标题|课程|截止日期(YYYY-MM-DD)|预计分钟|重要程度(1-5)|完成状态(0/1)\n";
    output << "# 以 # 开头的行是注释；标题和课程不能包含竖线字符。\n";
    output << "# nextId=" << nextId_ << "\n";

    for (std::size_t i = 0; i < tasks_.size(); ++i)
    {
        const Task &task = tasks_[i];
        output << task.id() << '|'
               << task.title() << '|'
               << task.course() << '|'
               << task.deadline().toString() << '|'
               << task.estimatedMinutes() << '|'
               << task.importance() << '|'
               << (task.isCompleted() ? 1 : 0) << '\n';
    }

    // 检查写入是否成功，并关闭文件
    if (!output.good())
    {
        error = "写入数据文件 " + filename + " 时发生错误，数据可能不完整";
        return false;
    }

    output.close();
    return true;
}

// 六.排序算法

ScheduleResult TaskManager::buildSchedule(int availableMinutes) const
{
    ScheduleResult result;
    result.availableMinutes = std::max(0, std::min(availableMinutes, MAX_DAILY_MINUTES));
    result.usedMinutes = 0;

    // 只考虑未完成任务，并按优先级从高到低排好序
    std::vector<const Task *> ordered = unfinishedTasksByPriority();
    int remainingTime = result.availableMinutes;

    /*
     *  生成当天学习安排的规则：
     *   优先级从高到低逐个尝试排序：
     *     - 预计用时 <= 剩余时间：排入，剩余时间减少；
     *     - 否则：记录原因，但不占用时间，继续尝试后面的任务。
     *   排入的任务总用时不会超过 availableMinutes。
     *   每个任务是否能排入，只取决于当前剩余时间。
     */
    for (std::size_t i = 0; i < ordered.size(); ++i)
    {
        const Task *task = ordered[i];

        if (task->estimatedMinutes() <= remainingTime)
        {
            result.scheduled.push_back(makeScheduleItem(*task));
            result.usedMinutes += task->estimatedMinutes();
            remainingTime -= task->estimatedMinutes();
        }
        else
        {
            UnscheduledItem item;
            item.taskId = task->id();
            item.title = task->title();

            if (task->estimatedMinutes() > result.availableMinutes)
            {
                item.reason = "预计用时 " + std::to_string(task->estimatedMinutes()) +
                              " 分钟，超过当天可用时间 " +
                              std::to_string(result.availableMinutes) + " 分钟";
            }
            else
            {
                item.reason = "剩余时间不足：需要 " +
                              std::to_string(task->estimatedMinutes()) +
                              " 分钟，当前仅剩 " +
                              std::to_string(remainingTime) + " 分钟";
            }
            result.unscheduled.push_back(item);
        }
    }

    return result;
}
