#include "Core.h"

#include <Windows.h>
#include <opencv2/imgcodecs.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>

namespace DigitalTwin
{
    namespace
    {
        double ParseTime(const std::string& text, bool local = false)
        {
            int year = 0;
            int month = 0;
            int day = 0;
            int hour = 0;
            int minute = 0;
            int second = 0;
            const int fields = sscanf_s(
                text.c_str(), "%d-%d-%dT%d:%d:%d", &year, &month, &day, &hour, &minute, &second
            );
            if (fields < 3 || month < 1 || month > 12 || day < 1 || day > 31)
            {
                throw std::invalid_argument("日期格式须为 YYYY-MM-DD 或 ISO 8601");
            }
            std::tm time = {};
            time.tm_year = year - 1900;
            time.tm_mon = month - 1;
            time.tm_mday = day;
            time.tm_hour = hour;
            time.tm_min = minute;
            time.tm_sec = second;
            time.tm_isdst = -1;
            const auto epoch = local ? std::mktime(&time) : _mkgmtime64(&time);
            double result = static_cast<double>(epoch);
            const auto offset = text.find_last_of("+-");
            if (!local && offset > 10 && offset != std::string::npos)
            {
                int offsetHours = 0;
                int offsetMinutes = 0;
                if (sscanf_s(text.c_str() + offset + 1, "%d:%d", &offsetHours, &offsetMinutes) == 2)
                {
                    result +=
                        (text[offset] == '+' ? -1 : 1) * (offsetHours * 3600 + offsetMinutes * 60);
                }
            }
            return result;
        }

        bool Contains(const std::string& value, const std::string& query)
        {
            auto text = Wide(value);
            auto search = Wide(query);
            std::transform(text.begin(), text.end(), text.begin(), towlower);
            std::transform(search.begin(), search.end(), search.begin(), towlower);
            return text.find(search) != std::wstring::npos;
        }

        std::string IdStem(std::string id)
        {
            std::erase(id, '-');
            return id;
        }

        Json BaseItem(const Json& sample)
        {
            const auto& decision = sample.at("Decision");
            const auto product = decision.value("Product", Json(nullptr));
            const auto state = sample.value("WorkflowState", std::string("旧版采样"));
            const bool sent = sample.value("Sent", false);
            const bool recognized = decision.value("Status", Json(1)) == Json(0)
                                    || decision.value("Status", Json(1)) == Json("Recognized");
            const auto item = sample.value("ItemId", Json(nullptr));
            return {
                {"SchemaVersion", 1},
                {"RunId", sample.at("RunId")},
                {"ItemId", item},
                {"Sequence", sample.value("Sequence", std::int64_t(0))},
                {"Time", sample.at("Time")},
                {"UpdatedAt", sample.at("Time")},
                {"Product", product.is_null() ? Json("未确定") : product.at("Name")},
                {"ProductId", product.is_null() ? Json(nullptr) : product.at("Id")},
                {"Recognized", recognized},
                {"Sent", sent},
                {"State", state},
                {"Area", decision.value("Area", Json(nullptr))},
                {"Perimeter", decision.value("Perimeter", Json(nullptr))},
                {"Method", decision.value("Method", "Contour")},
                {"Yolo", decision.value("Yolo", Json(nullptr))},
                {"ElapsedMs", sample.value("ElapsedMs", 0.0)},
                {"Endpoint", "旧日志未记录"},
                {"ContextHash", "旧日志未记录"},
                {"ImageNote", "旧日志无图片"},
                {"LegacySample", item.is_null() || item == ""},
                {"ExecutionDomain", sample.value("ExecutionDomain", "RobotTcp")},
                {"Outcome",
                 state.find("异常") != std::string::npos ? "Failed"
                 : state.ends_with("已完成")             ? "Completed"
                 : sent                                  ? "Sent"
                                                         : "Unknown"}
            };
        }

        std::string CsvCell(std::string value)
        {
            const auto first = value.find_first_not_of(" \t\r\n");
            if (first != std::string::npos
                && std::string("=+-@").find(value[first]) != std::string::npos)
            {
                value.insert(value.begin(), '\'');
            }
            std::string result = "\"";
            for (const char character : value)
            {
                if (character == '"')
                {
                    result += '"';
                }
                result += character;
            }
            return result + '"';
        }

        std::string ScalarText(const Json& value)
        {
            return value.is_null()     ? std::string()
                   : value.is_string() ? value.get<std::string>()
                                       : value.dump();
        }

        void WriteZip(
            const fs::path& destination,
            const std::vector<std::pair<std::string, std::string>>& entries
        )
        {
            struct Entry
            {
                std::string name;
                std::uint32_t crc;
                std::uint32_t size;
                std::uint32_t offset;
            };

            std::vector<Entry> directory;
            std::string output;
            const auto word = [&](std::uint16_t value)
            {
                output += static_cast<char>(value & 255);
                output += static_cast<char>((value >> 8) & 255);
            };
            const auto integer = [&](std::uint32_t value)
            {
                word(static_cast<std::uint16_t>(value & 65535));
                word(static_cast<std::uint16_t>(value >> 16));
            };
            for (const auto& [name, bytes] : entries)
            {
                if (bytes.size() > 512ULL * 1024 * 1024
                    || output.size() + bytes.size() > 1024ULL * 1024 * 1024)
                {
                    throw std::runtime_error("证据包超过容量限制");
                }
                std::uint32_t crc = 0xFFFFFFFF;
                for (const unsigned char value : bytes)
                {
                    crc ^= value;
                    for (int bit = 0; bit < 8; ++bit)
                    {
                        crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
                    }
                }
                crc ^= 0xFFFFFFFF;
                const Entry entry{
                    name,
                    crc,
                    static_cast<std::uint32_t>(bytes.size()),
                    static_cast<std::uint32_t>(output.size())
                };
                directory.push_back(entry);
                integer(0x04034B50);
                word(20);
                word(0x800);
                word(0);
                word(0);
                word(0);
                integer(crc);
                integer(entry.size);
                integer(entry.size);
                word(static_cast<std::uint16_t>(name.size()));
                word(0);
                output += name;
                output += bytes;
            }
            const auto start = static_cast<std::uint32_t>(output.size());
            for (const auto& entry : directory)
            {
                integer(0x02014B50);
                word(20);
                word(20);
                word(0x800);
                word(0);
                word(0);
                word(0);
                integer(entry.crc);
                integer(entry.size);
                integer(entry.size);
                word(static_cast<std::uint16_t>(entry.name.size()));
                word(0);
                word(0);
                word(0);
                word(0);
                integer(0);
                integer(entry.offset);
                output += entry.name;
            }
            const auto size = static_cast<std::uint32_t>(output.size()) - start;
            integer(0x06054B50);
            word(0);
            word(0);
            word(static_cast<std::uint16_t>(directory.size()));
            word(static_cast<std::uint16_t>(directory.size()));
            integer(size);
            integer(start);
            word(0);
            AtomicWrite(destination, output);
        }
    }

    HistoryResult QueryHistory(
        const fs::path& directory, const HistoryQuery& query, std::stop_token stop
    )
    {
        HistoryResult result;
        std::vector<Json> rows;
        const auto from =
            query.from.empty() ? -1e20 : ParseTime(query.from, query.from.size() == 10);
        const auto until = query.until.empty() ? 1e20
                                               : ParseTime(query.until, query.until.size() == 10)
                                                     + (query.until.size() == 10 ? 86400 : 0);
        if (until <= from)
        {
            throw std::invalid_argument("结束日期须晚于开始日期");
        }
        if (fs::exists(directory))
        {
            for (const auto& file : fs::directory_iterator(directory))
            {
                if (stop.stop_requested())
                {
                    throw std::runtime_error("历史查询已取消");
                }
                if (!file.is_regular_file() || file.path().extension() != L".jsonl")
                {
                    continue;
                }
                const fs::path trace = file.path().wstring() + L".trace";
                if (fs::is_directory(trace))
                {
                    for (const auto& itemFile : fs::directory_iterator(trace))
                    {
                        if (stop.stop_requested())
                        {
                            throw std::runtime_error("历史查询已取消");
                        }
                        if (!itemFile.path().wstring().ends_with(L".item.json"))
                        {
                            continue;
                        }
                        try
                        {
                            auto item = Json::parse(ReadText(itemFile.path()));
                            const auto elapsed = item.at("ElapsedMs").get<double>();
                            const auto outcome = item.at("Outcome").get<std::string>();
                            if (item.at("SchemaVersion") != 1
                                || item.at("RunId").get<std::string>().empty()
                                || item.at("ItemId").is_null() || !std::isfinite(elapsed)
                                || elapsed < 0
                                || (outcome != "Observing" && outcome != "Sent"
                                    && outcome != "Completed" && outcome != "Failed"
                                    && outcome != "Unknown"))
                            {
                                throw std::invalid_argument("无效的逐件快照");
                            }
                            item["DirectoryPath"] = Utf8(trace.wstring());
                            rows.push_back(std::move(item));
                        }
                        catch (const std::exception& error)
                        {
                            result.warnings.push_back(
                                Utf8(itemFile.path().filename().wstring()) + ": " + error.what()
                            );
                        }
                    }
                }
                else
                {
                    std::ifstream stream(file.path(), std::ios::binary);
                    if (!stream)
                    {
                        result.warnings.push_back(
                            Utf8(file.path().filename().wstring()) + ": 无法读取历史日志"
                        );
                        continue;
                    }
                    std::string line;
                    std::map<std::string, Json> pieces;
                    int number = 0;
                    while (std::getline(stream, line))
                    {
                        if (stop.stop_requested())
                        {
                            throw std::runtime_error("历史查询已取消");
                        }
                        ++number;
                        try
                        {
                            auto value = Json::parse(line);
                            if (value.contains("Type"))
                            {
                                if (!value.contains("ItemId") || !value.at("ItemId").is_string()
                                    || value.at("ItemId").get<std::string>().empty())
                                {
                                    continue;
                                }
                                const auto key = value.at("RunId").get<std::string>() + ":"
                                                 + value.at("ItemId").get<std::string>();
                                if (!pieces.contains(key))
                                {
                                    Json dummy = {
                                        {"RunId", value.at("RunId")},
                                        {"ItemId", value.at("ItemId")},
                                        {"Time", value.at("Time")},
                                        {"Decision", {{"Status", 1}}}
                                    };
                                    pieces[key] = BaseItem(dummy);
                                }
                                auto& item = pieces.at(key);
                                const auto state =
                                    value.value("State", std::string("有发送意图，结果未知"));
                                if (value.at("Type") == "robot_state")
                                {
                                    item["Sent"] = true;
                                    item["State"] = state;
                                    item["Outcome"] =
                                        state.ends_with("已完成") ? "Completed" : "Unknown";
                                }
                                continue;
                            }
                            auto item = BaseItem(value);
                            if (item.at("LegacySample").get<bool>())
                            {
                                rows.push_back(std::move(item));
                                continue;
                            }
                            const auto key = item.at("RunId").get<std::string>() + ":"
                                             + item.at("ItemId").get<std::string>();
                            if (pieces.contains(key))
                            {
                                const auto& previous = pieces.at(key);
                                item["Time"] = previous.at("Time");
                                item["Recognized"] = item.at("Recognized").get<bool>()
                                                     || previous.at("Recognized").get<bool>();
                                item["Sent"] =
                                    item.at("Sent").get<bool>() || previous.at("Sent").get<bool>();
                                if (item.at("ProductId").is_null())
                                {
                                    item["Product"] = previous.at("Product");
                                    item["ProductId"] = previous.at("ProductId");
                                }
                                const auto oldOutcome = previous.at("Outcome").get<std::string>();
                                if ((oldOutcome == "Completed" || oldOutcome == "Failed"
                                     || oldOutcome == "Sent")
                                    && item.at("Outcome") == "Unknown")
                                {
                                    continue;
                                }
                            }
                            pieces[key] = std::move(item);
                        }
                        catch (const std::exception&)
                        {
                            result.warnings.push_back(
                                Utf8(file.path().filename().wstring()) + " 第 "
                                + std::to_string(number) + " 行无效或未写完"
                            );
                        }
                    }
                    for (auto& [key, item] : pieces)
                    {
                        rows.push_back(std::move(item));
                    }
                }
            }
        }
        Json summary = {
            {"Items", 0},
            {"Recognized", 0},
            {"Sent", 0},
            {"Completed", 0},
            {"SimulationCompleted", 0},
            {"Failed", 0},
            {"TimedOut", 0},
            {"Unknown", 0},
            {"LegacySamples", 0}
        };
        double elapsed = 0;
        int timed = 0;
        for (auto& item : rows)
        {
            try
            {
                const auto time = ParseTime(item.at("Time").get<std::string>());
                const auto outcome = item.value("Outcome", "Unknown");
                if (time < from || time >= until
                    || !Contains(item.value("Product", ""), query.product)
                    || !Contains(item.value("Endpoint", ""), query.endpoint)
                    || (!query.outcome.empty() && outcome != query.outcome))
                {
                    continue;
                }
                if (item.value("LegacySample", false))
                {
                    summary["LegacySamples"] = summary.at("LegacySamples").get<int>() + 1;
                }
                else
                {
                    const auto increment = [&](const char* key, bool condition)
                    {
                        if (condition)
                        {
                            summary[key] = summary.at(key).get<int>() + 1;
                        }
                    };
                    increment("Items", true);
                    increment("Recognized", item.value("Recognized", false));
                    increment("Sent", item.value("Sent", false));
                    increment("Completed", outcome == "Completed");
                    increment(
                        "SimulationCompleted",
                        outcome == "Completed"
                            && item.value("ExecutionDomain", "RobotTcp") == "TwinSimulation"
                    );
                    increment("Failed", outcome == "Failed");
                    increment(
                        "TimedOut",
                        item.value("State", std::string()).find("超时") != std::string::npos
                    );
                    increment("Unknown", outcome == "Unknown" || outcome == "Observing");
                    const auto duration = item.value("ElapsedMs", 0.0);
                    if (duration > 0 && std::isfinite(duration))
                    {
                        elapsed += duration;
                        ++timed;
                    }
                }
                result.items.push_back(std::move(item));
            }
            catch (const std::exception& error)
            {
                result.warnings.push_back(error.what());
            }
        }
        std::sort(
            result.items.begin(),
            result.items.end(),
            [](const auto& a, const auto& b)
            {
                return ParseTime(a.at("Time").template get<std::string>())
                       > ParseTime(b.at("Time").template get<std::string>());
            }
        );
        summary["AverageElapsedMs"] = timed ? elapsed / timed : 0;
        summary["RecognitionPercent"] =
            summary.at("Items").get<int>()
                ? summary.at("Recognized").get<int>() * 100.0 / summary.at("Items").get<int>()
                : 0;
        result.summary = std::move(summary);
        return result;
    }

    fs::path EvidencePath(const Json& item, const std::string& relative)
    {
        if (relative.empty() || !item.contains("DirectoryPath")
            || fs::path(Wide(relative)).is_absolute())
        {
            return {};
        }
        const auto root =
            fs::weakly_canonical(fs::path(Wide(item.at("DirectoryPath").get<std::string>())));
        const auto candidate = fs::weakly_canonical(root / Wide(relative));
        const auto prefix = root.wstring() + L"\\";
        const auto path = candidate.wstring();
        if (path.size() <= prefix.size()
            || _wcsnicmp(path.c_str(), prefix.c_str(), prefix.size()) != 0
            || !fs::is_regular_file(candidate))
        {
            return {};
        }
        return candidate;
    }

    std::string ReadHistoryContext(const Json& item)
    {
        const auto path = EvidencePath(item, "context.json");
        if (path.empty())
        {
            return "旧记录没有独立参数快照";
        }
        const auto text = ReadText(path, 32 * 1024 * 1024);
        if (Sha256(text) != item.at("ContextHash").get<std::string>())
        {
            throw std::runtime_error("参数快照指纹不匹配，文件可能已被修改");
        }
        return text;
    }

    void ExportHistoryCsv(const fs::path& path, const std::vector<Json>& items)
    {
        std::ostringstream stream;
        stream
            << "\xEF\xBB\xBF到料时间,运行编号,件编号,产品,识别成功,已发送,结果,状态,耗时ms,执行端,参数指纹,图片说明,识别引擎,轨迹编号,模型类别,置信度,执行域\r\n";
        for (const auto& item : items)
        {
            Json target = Json::object();
            const auto evidence = item.value("Yolo", Json(nullptr));
            if (!evidence.is_null())
            {
                for (const auto& candidate : evidence.at("Targets"))
                {
                    if (candidate.at("TrackId") == evidence.at("SelectedTrackId"))
                    {
                        target = candidate;
                    }
                }
            }
            std::vector<Json> cells;
            for (const auto* key :
                 {"Time",
                  "RunId",
                  "ItemId",
                  "Product",
                  "Recognized",
                  "Sent",
                  "Outcome",
                  "State",
                  "ElapsedMs",
                  "Endpoint",
                  "ContextHash",
                  "ImageNote",
                  "Method"})
            {
                cells.push_back(item.value(key, Json(nullptr)));
            }
            cells.push_back(target.value("TrackId", Json(nullptr)));
            cells.push_back(
                target.contains("Detection") ? target.at("Detection").at("ClassId") : Json(nullptr)
            );
            cells.push_back(
                target.contains("Detection") ? target.at("Detection").at("Confidence")
                                             : Json(nullptr)
            );
            cells.push_back(item.value("ExecutionDomain", Json("RobotTcp")));
            for (std::size_t index = 0; index < cells.size(); ++index)
            {
                if (index)
                {
                    stream << ',';
                }
                stream << CsvCell(ScalarText(cells[index]));
            }
            stream << "\r\n";
        }
        AtomicWrite(path, stream.str());
    }

    void ExportEvidenceZip(const fs::path& path, const Json& item)
    {
        auto snapshot = item;
        snapshot.erase("DirectoryPath");
        std::vector<std::pair<std::string, std::string>> entries = {
            {"item.json", snapshot.dump(2)}
        };
        const auto context = EvidencePath(item, "context.json");
        if (!context.empty())
        {
            entries.emplace_back("context.json", ReadHistoryContext(item));
        }
        std::string missing;
        for (const auto* key : {"OriginalImage", "AnnotatedImage"})
        {
            const auto relative = item.contains(key) && item.at(key).is_string()
                                      ? item.at(key).get<std::string>()
                                      : "";
            const auto image = EvidencePath(item, relative);
            if (image.empty())
            {
                missing += std::string(key) + ": 图片缺失、未留存或已清理\n";
            }
            else
            {
                entries.emplace_back(
                    Utf8(image.filename().wstring()), ReadText(image, 512ULL * 1024 * 1024)
                );
            }
        }
        entries.emplace_back("image-notes.txt", missing.empty() ? "图片证据完整" : missing);
        WriteZip(path, entries);
    }

    RunTrace::RunTrace(
        const fs::path& log,
        const std::string& runId,
        const std::vector<Product>& products,
        const Preferences& settings,
        Json metadata
    )
        : directory_(log.wstring() + L".trace"), root_(log.parent_path()),
          settings_(DefaultHistorySettings()), runId_(runId),
          endpoint_(
              settings.useTwinSimulation ? "本机沙盘 / 命名管道"
                                         : settings.host + ":" + std::to_string(settings.port)
          ),
          domain_(settings.useTwinSimulation ? "TwinSimulation" : "RobotTcp")
    {
        if (fs::exists(root_ / L"history-settings.json"))
        {
            settings_.update(Json::parse(ReadText(root_ / L"history-settings.json")));
        }
        ValidateHistorySettings(settings_);
        auto profiles = Json::array();
        for (const auto& product : products)
        {
            profiles.push_back(product.ToJson());
        }
        const Json context = {
            {"SchemaVersion", 1},
            {"RunId", runId},
            {"Time", Timestamp()},
            {"InputSource",
             settings.useImageSequence    ? "ImageSequence"
             : settings.useTwinSimulation ? "ProductSamples"
                                          : "Camera"},
            {"Algorithm",
             settings.engine == "Contour" ? "ContourAreaPerimeter/v3-gray-before-filter"
                                          : settings.engine},
            {"Model", metadata.is_null() ? Json("不适用：当前使用轮廓配方") : metadata},
            {"ApplicationVersion", "3.0.0-native"},
            {"OpenCvVersion", CV_VERSION},
            {"Automation", settings.AutomationJson()},
            {"Products", profiles}
        };
        const auto text = context.dump();
        hash_ = Sha256(text);
        fs::create_directories(directory_);
        AtomicWrite(directory_ / L"context.json", text);
        try
        {
            Prune(0);
        }
        catch (const fs::filesystem_error&)
        {
            // 图片清理失败不应阻止业务记录；保存图片时会单独记录失败原因。
        }
    }

    void RunTrace::Save()
    {
        auto snapshot = item_;
        snapshot.erase("DirectoryPath");
        AtomicWrite(
            directory_ / (Wide(item_.at("ItemId").get<std::string>()) + L".item.json"),
            snapshot.dump(2)
        );
    }

    void RunTrace::Observe(
        const std::string& id,
        std::int64_t sequence,
        const cv::Mat& original,
        const Decision& decision,
        bool decisive
    )
    {
        if (!item_.is_null() && item_.value("ItemId", "") == id && !decisive)
        {
            return;
        }
        const auto time = !item_.is_null() && item_.value("ItemId", "") == id ? item_.at("Time")
                                                                              : Json(Timestamp());
        item_ = {
            {"SchemaVersion", 1},
            {"RunId", runId_},
            {"ItemId", id},
            {"Sequence", sequence},
            {"Time", time},
            {"UpdatedAt", Timestamp()},
            {"Product", decision.product ? decision.product->name : "未确定"},
            {"ProductId", decision.product ? Json(decision.product->id) : Json(nullptr)},
            {"Recognized", decisive && decision.status == RecognitionStatus::Recognized},
            {"Sent", false},
            {"Outcome", "Observing"},
            {"State", "到料，等待稳定识别"},
            {"ElapsedMs", 0.0},
            {"Area", decision.hasGeometry ? Json(decision.area) : Json(nullptr)},
            {"Perimeter", decision.hasGeometry ? Json(decision.perimeter) : Json(nullptr)},
            {"Method", decision.method},
            {"Yolo", decision.yoloEvidence},
            {"Endpoint", endpoint_},
            {"ContextHash", hash_},
            {"ExecutionDomain", domain_},
            {"LegacySample", false},
            {"ImageNote", settings_.at("SaveImages").get<bool>() ? "尚未保存" : "已关闭图片留存"}
        };
        Save();
        if (settings_.at("SaveImages").get<bool>())
        {
            try
            {
                const auto stem = IdStem(id) + "_" + std::to_string(sequence);
                const auto first = "images/" + stem + "_original.png";
                const auto second = "images/" + stem + "_annotated.png";
                // 以编码后的实际长度控制容量，当前物件图片不参与清理。
                std::vector<unsigned char> sourceBytes;
                std::vector<unsigned char> resultBytes;
                cv::imencode(".png", original, sourceBytes);
                cv::imencode(".png", decision.display, resultBytes);
                if (Prune(sourceBytes.size() + resultBytes.size()))
                {
                    AtomicWrite(
                        directory_ / Wide(first),
                        std::string(sourceBytes.begin(), sourceBytes.end())
                    );
                    AtomicWrite(
                        directory_ / Wide(second),
                        std::string(resultBytes.begin(), resultBytes.end())
                    );
                    item_["OriginalImage"] = first;
                    item_["AnnotatedImage"] = second;
                    item_["ImageNote"] = "已保存；图片可能按保留策略清理";
                }
                else
                {
                    item_["ImageNote"] = "图片容量不足，已保留业务记录";
                }
            }
            catch (const std::exception& error)
            {
                item_["ImageNote"] = std::string("图片保存失败：") + error.what();
            }
            Save();
        }
    }

    void RunTrace::State(
        const std::string& state, const std::string& outcome, bool sent, double elapsedMs
    )
    {
        if (item_.is_null())
        {
            return;
        }
        item_["UpdatedAt"] = Timestamp();
        item_["State"] = state;
        item_["Outcome"] = outcome;
        item_["Sent"] = sent || item_.at("Sent").get<bool>();
        if (elapsedMs > 0)
        {
            item_["ElapsedMs"] = elapsedMs;
        }
        Save();
    }

    void RunTrace::Stop(const std::string& reason)
    {
        if (!item_.is_null() && item_.at("Outcome") == "Observing")
        {
            State(reason, "Unknown", item_.at("Sent").get<bool>());
        }
    }

    bool RunTrace::Prune(std::uintmax_t incoming)
    {
        std::vector<fs::directory_entry> images;
        std::uintmax_t total = 0;
        for (const auto& directory : fs::directory_iterator(root_))
        {
            if (!directory.is_directory() || directory.is_symlink()
                || !directory.path().wstring().ends_with(L".jsonl.trace"))
            {
                continue;
            }
            const auto folder = directory.path() / L"images";
            if (!fs::is_directory(folder) || fs::is_symlink(folder))
            {
                continue;
            }
            for (const auto& file : fs::directory_iterator(folder))
            {
                if (file.is_regular_file() && !file.is_symlink()
                    && file.path().extension() == L".png")
                {
                    images.push_back(file);
                    total += file.file_size();
                }
            }
        }
        std::sort(
            images.begin(),
            images.end(),
            [](const auto& a, const auto& b)
            {
                return a.last_write_time() < b.last_write_time();
            }
        );
        const auto limit = settings_.at("ImageLimitMb").get<std::uintmax_t>() * 1024 * 1024;
        const auto expires = fs::file_time_type::clock::now()
                             - std::chrono::hours(24 * settings_.at("RetentionDays").get<int>());
        const auto protectedStem =
            item_.is_null() ? std::string() : IdStem(item_.at("ItemId").get<std::string>());
        for (const auto& image : images)
        {
            const bool active =
                !protectedStem.empty() && image.path().parent_path() == directory_ / L"images"
                && Utf8(image.path().filename().wstring()).starts_with(protectedStem);
            if (!active && (image.last_write_time() < expires || total + incoming > limit))
            {
                std::error_code error;
                const auto size = image.file_size();
                if (fs::remove(image.path(), error))
                {
                    total -= size;
                }
            }
        }
        return total + incoming <= limit;
    }
}
