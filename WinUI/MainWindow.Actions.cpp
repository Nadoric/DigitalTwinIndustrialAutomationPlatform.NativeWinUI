#include "MainWindow.h"

#include <ShObjIdl.h>
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <sstream>

namespace DigitalTwin::UI
{
    namespace
    {
        fs::path ShellPath(IShellItem* item)
        {
            PWSTR path = nullptr;
            winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
            fs::path result(path);
            CoTaskMemFree(path);
            return result;
        }

        bool ImageExtension(const fs::path& path)
        {
            auto extension = path.extension().wstring();
            std::transform(extension.begin(), extension.end(), extension.begin(), towlower);
            const std::set<std::wstring> extensions = {
                L".png", L".jpg", L".jpeg", L".bmp", L".tif", L".tiff", L".webp"
            };
            return extensions.contains(extension);
        }

        std::string Csv(const std::string& value)
        {
            std::string result = "\"";
            for (const char character : value)
            {
                if (character == '"')
                {
                    result += '"';
                }
                result += character;
            }
            result += '"';
            return result;
        }

        std::wstring FileTimeText(FILETIME time)
        {
            FILETIME local;
            SYSTEMTIME system;
            FileTimeToLocalFileTime(&time, &local);
            FileTimeToSystemTime(&local, &system);
            wchar_t buffer[40] = {};
            swprintf_s(
                buffer,
                L"%04u-%02u-%02u %02u:%02u:%02u",
                system.wYear,
                system.wMonth,
                system.wDay,
                system.wHour,
                system.wMinute,
                system.wSecond
            );
            return buffer;
        }
    }

    std::vector<fs::path> MainWindow::PickFiles(bool multiple)
    {
        winrt::com_ptr<IFileOpenDialog> dialog;
        winrt::check_hresult(CoCreateInstance(
            CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put())
        ));
        DWORD options = 0;
        winrt::check_hresult(dialog->GetOptions(&options));
        winrt::check_hresult(dialog->SetOptions(
            options | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM
            | (multiple ? FOS_ALLOWMULTISELECT : 0)
        ));
        const COMDLG_FILTERSPEC filters[] = {
            {L"图像文件", L"*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.webp"}, {L"所有文件", L"*.*"}
        };
        winrt::check_hresult(dialog->SetFileTypes(2, filters));
        const auto result = dialog->Show(Handle());
        if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        {
            return {};
        }
        winrt::check_hresult(result);
        winrt::com_ptr<IShellItemArray> items;
        winrt::check_hresult(dialog->GetResults(items.put()));
        DWORD count = 0;
        winrt::check_hresult(items->GetCount(&count));
        std::vector<fs::path> paths;
        for (DWORD index = 0; index < count; ++index)
        {
            winrt::com_ptr<IShellItem> item;
            winrt::check_hresult(items->GetItemAt(index, item.put()));
            paths.push_back(ShellPath(item.get()));
        }
        return paths;
    }

    fs::path MainWindow::PickFolder()
    {
        winrt::com_ptr<IFileOpenDialog> dialog;
        winrt::check_hresult(CoCreateInstance(
            CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put())
        ));
        DWORD options = 0;
        winrt::check_hresult(dialog->GetOptions(&options));
        winrt::check_hresult(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM));
        const auto result = dialog->Show(Handle());
        if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        {
            return {};
        }
        winrt::check_hresult(result);
        winrt::com_ptr<IShellItem> item;
        winrt::check_hresult(dialog->GetResult(item.put()));
        return ShellPath(item.get());
    }

    fs::path MainWindow::PickSave(
        const wchar_t* filter, const wchar_t* extension, const wchar_t* suggested
    )
    {
        winrt::com_ptr<IFileSaveDialog> dialog;
        winrt::check_hresult(CoCreateInstance(
            CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put())
        ));
        const COMDLG_FILTERSPEC filters[] = {{L"保存文件", filter}};
        winrt::check_hresult(dialog->SetFileTypes(1, filters));
        winrt::check_hresult(dialog->SetDefaultExtension(extension));
        winrt::check_hresult(dialog->SetFileName(suggested));
        const auto result = dialog->Show(Handle());
        if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        {
            return {};
        }
        winrt::check_hresult(result);
        winrt::com_ptr<IShellItem> item;
        winrt::check_hresult(dialog->GetResult(item.put()));
        return ShellPath(item.get());
    }

    void MainWindow::ImportImages()
    {
        if (CanProcess(false))
        {
            ImportPaths(PickFiles(true));
        }
    }

    void MainWindow::ImportFolder()
    {
        if (!CanProcess(false))
        {
            return;
        }
        const auto directory = PickFolder();
        if (directory.empty())
        {
            return;
        }
        auto paths = std::make_shared<std::vector<fs::path>>();
        RunBackground(
            L"正在扫描图像目录……",
            [=]
            {
                for (const auto& entry : fs::directory_iterator(directory))
                {
                    if (entry.is_regular_file() && ImageExtension(entry.path()))
                    {
                        paths->push_back(entry.path());
                    }
                }
                std::sort(paths->begin(), paths->end());
            },
            [this, paths]
            {
                ImportPaths(*paths);
            }
        );
    }

    void MainWindow::ImportPaths(const std::vector<fs::path>& paths)
    {
        if (paths.empty())
        {
            return;
        }
        for (const auto& path : paths)
        {
            const auto absolute = fs::absolute(path);
            if (std::find(files_.begin(), files_.end(), absolute) == files_.end())
            {
                files_.push_back(absolute);
            }
        }
        FilterFiles();
        LoadFile(paths.front());
    }

    void MainWindow::LoadFile(const fs::path& path)
    {
        if (!CanProcess(false))
        {
            return;
        }
        auto image = std::make_shared<cv::Mat>();
        RunBackground(
            L"正在读取图像……",
            [=]
            {
                *image = ReadImage(path);
            },
            [this, image, path]
            {
                NavigateFeature(L"workspace");
                SetSource(std::move(*image), path.wstring());
                status_.Text(L"图像已加载");
            }
        );
    }

    void MainWindow::FilterFiles()
    {
        auto query = std::wstring(search_.Text());
        std::transform(query.begin(), query.end(), query.begin(), towlower);
        filesView_.Items().Clear();
        visibleFiles_.clear();
        for (const auto& file : files_)
        {
            auto text = file.wstring();
            std::transform(text.begin(), text.end(), text.begin(), towlower);
            if (!query.empty() && text.find(query) == std::wstring::npos)
            {
                continue;
            }
            visibleFiles_.push_back(file);
            auto item = Panel();
            item.Children().Append(Text(file.filename().wstring(), 15));
            WIN32_FILE_ATTRIBUTE_DATA attributes = {};
            std::wstring details = file.wstring();
            if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &attributes))
            {
                const auto size = (static_cast<std::uint64_t>(attributes.nFileSizeHigh) << 32)
                                  | attributes.nFileSizeLow;
                details += L"\n" + std::to_wstring(size / 1024) + L" KB · "
                           + FileTimeText(attributes.ftCreationTime);
            }
            auto subtitle = Text(details, 12);
            subtitle.Opacity(.65);
            item.Children().Append(subtitle);
            filesView_.Items().Append(item);
        }
    }

    void MainWindow::SaveImage()
    {
        if (!CanProcess() || display_.empty())
        {
            return;
        }
        const auto path =
            PickSave(L"*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff", L"png", L"处理结果.png");
        if (!path.empty())
        {
            const auto image = display_;
            RunBackground(
                L"正在保存图像……",
                [=]
                {
                    WriteImage(path, image);
                }
            );
        }
    }

    void MainWindow::ChooseTemplate()
    {
        const auto paths = PickFiles(false);
        if (paths.empty())
        {
            return;
        }
        auto image = std::make_shared<cv::Mat>();
        RunBackground(
            L"正在读取模板……",
            [=]
            {
                *image = ReadImage(paths.front());
            },
            [this, image]
            {
                template_ = std::move(*image);
                status_.Text(L"模板已加载");
            }
        );
    }

    void MainWindow::CloseImage()
    {
        if (busy_ || closing_ || automatic_)
        {
            return;
        }
        if (previewing_)
        {
            deviceThread_.request_stop();
            ++deviceGeneration_;
            RunBackground(
                L"正在停止预览并关闭图像……",
                [this]
                {
                    if (deviceThread_.joinable())
                    {
                        deviceThread_.join();
                    }
                },
                [this]
                {
                    previewing_ = false;
                    latestFrame_.release();
                    CloseImage();
                }
            );
            return;
        }
        if (CanProcess(false))
        {
            source_.release();
            sourceName_.clear();
            InvalidateTraining();
            ShowImage({});
            sourceText_.Text(L"尚未选择图像");
            UpdateUi();
        }
    }

    void MainWindow::ShowProperties()
    {
        if (!CanProcess())
        {
            return;
        }
        std::wstring details = sourceName_ + L"\n\n原图：" + std::to_wstring(source_.cols) + L" × "
                               + std::to_wstring(source_.rows) + L"\n通道："
                               + std::to_wstring(source_.channels());
        WIN32_FILE_ATTRIBUTE_DATA attributes = {};
        if (GetFileAttributesExW(sourceName_.c_str(), GetFileExInfoStandard, &attributes))
        {
            details += L"\n创建时间：" + FileTimeText(attributes.ftCreationTime) + L"\n修改时间："
                       + FileTimeText(attributes.ftLastWriteTime);
        }
        Message(L"图像属性", details);
    }

    void MainWindow::SaveProductClass()
    {
        if (!CanProcess() || !measurement_ || !measurement_->IsSingleTarget())
        {
            return;
        }
        const auto directory = fs::path(std::wstring(productDirectory_.Text()));
        if (directory.empty())
        {
            throw std::invalid_argument("请选择产品保存目录");
        }
        auto wideName = std::wstring(productName_.Text());
        const auto begin = wideName.find_first_not_of(L" \t\r\n");
        const auto end = wideName.find_last_not_of(L" \t\r\n");
        wideName =
            begin == std::wstring::npos ? std::wstring() : wideName.substr(begin, end - begin + 1);
        const auto name = Utf8(wideName);
        if (std::any_of(
                products_.begin(),
                products_.end(),
                [&](const auto& product)
                {
                    return _wcsicmp(Wide(product.name).c_str(), Wide(name).c_str()) == 0;
                }
            ))
        {
            throw std::invalid_argument("当前产品库已有同名产品；请改名或移出旧类，档案不会覆盖。");
        }
        const auto original = trainingOriginal_;
        const auto measured = *measurement_;
        const auto recipe = trainingRecipe_;
        auto updated = std::make_shared<std::vector<Product>>(products_);
        RunBackground(
            L"正在保存产品档案……",
            [this, directory, name, original, measured, recipe, updated]
            {
                updated->push_back(SaveProduct(directory, name, original, measured, recipe));
                SaveIndex(dataDirectory_ / L"product-library.json", *updated);
            },
            [this, updated, directory]
            {
                products_ = std::move(*updated);
                preferences_.productDirectory = directory;
                RefreshProducts();
                status_.Text(L"产品档案与库索引已保存");
            }
        );
    }

    void MainWindow::LoadProductLibrary()
    {
        const auto directory = PickFolder();
        if (directory.empty())
        {
            return;
        }
        auto updated = std::make_shared<std::vector<Product>>(products_);
        auto errors = std::make_shared<std::vector<std::string>>();
        RunBackground(
            L"正在载入产品库……",
            [this, updated, directory, errors]
            {
                for (auto& product : LoadProducts(directory, errors.get()))
                {
                    if (std::any_of(
                            updated->begin(),
                            updated->end(),
                            [&](const auto& existing)
                            {
                                return existing.id != product.id
                                       && _wcsicmp(
                                              Wide(existing.name).c_str(),
                                              Wide(product.name).c_str()
                                          ) == 0;
                            }
                        ))
                    {
                        errors->push_back("跳过重名产品：" + product.name);
                        continue;
                    }
                    const auto previous = std::find_if(
                        updated->begin(),
                        updated->end(),
                        [&](const auto& existing)
                        {
                            return existing.id == product.id;
                        }
                    );
                    if (previous == updated->end())
                    {
                        updated->push_back(std::move(product));
                    }
                    else
                    {
                        *previous = std::move(product);
                    }
                }
                SaveIndex(dataDirectory_ / L"product-library.json", *updated);
            },
            [this, updated, errors]
            {
                products_ = std::move(*updated);
                RefreshProducts();
                status_.Text(L"产品库已载入 · 未导入 " + std::to_wstring(errors->size()) + L" 项");
                if (!errors->empty())
                {
                    std::string details;
                    for (const auto& error : *errors)
                    {
                        details += error + "\n";
                    }
                    Message(L"部分产品类未加载", Wide(details));
                }
            }
        );
    }

    void MainWindow::RefreshProducts()
    {
        productsView_.Items().Clear();
        for (const auto& product : products_)
        {
            auto item = Panel();
            item.Children().Append(Text(Wide(product.name), 16));
            const auto description =
                std::to_wstring(product.width) + L" × " + std::to_wstring(product.height)
                + (product.schemaVersion == 1 ? L" · 旧版流程，请重新建档" : L" · 灰度优先配方");
            item.Children().Append(Text(description, 12));
            productsView_.Items().Append(item);
        }
        productDetails_.Text(L"");
        RefreshFeatureProducts();
        UpdateUi();
    }

    void MainWindow::SaveLibraryIndex()
    {
        const auto products = products_;
        RunBackground(
            L"正在保存产品索引……",
            [this, products]
            {
                SaveIndex(dataDirectory_ / L"product-library.json", products);
            }
        );
    }

    void MainWindow::UseProduct()
    {
        const auto index = productsView_.SelectedIndex();
        if (index < 0 || static_cast<std::size_t>(index) >= products_.size())
        {
            return;
        }
        const auto product = products_[index];
        auto image = std::make_shared<cv::Mat>();
        RunBackground(
            L"正在读取产品样本……",
            [=]
            {
                *image = ReadImage(product.directory / L"original.png");
            },
            [this, image, product]
            {
                preferences_.recipe = product.recipe;
                LoadRecipeFields();
                SyncThreshold();
                SetSource(std::move(*image), (product.directory / L"original.png").wstring());
                productName_.Text(Wide(product.name));
                status_.Text(L"已载入产品样本及原配方");
            }
        );
    }

    void MainWindow::RemoveProduct()
    {
        const auto index = productsView_.SelectedIndex();
        if (index < 0 || static_cast<std::size_t>(index) >= products_.size())
        {
            return;
        }
        auto updated = std::make_shared<std::vector<Product>>(products_);
        updated->erase(updated->begin() + index);
        RunBackground(
            L"正在更新产品索引……",
            [this, updated]
            {
                SaveIndex(dataDirectory_ / L"product-library.json", *updated);
            },
            [this, updated]
            {
                products_ = std::move(*updated);
                RefreshProducts();
                status_.Text(L"已移出产品库，档案仍保留在原目录。");
            }
        );
    }

    void MainWindow::ExportCsv()
    {
        const auto path = PickSave(L"*.csv", L"csv", L"人工检测记录.csv");
        if (path.empty())
        {
            return;
        }
        const auto records = manualRecords_;
        RunBackground(
            L"正在导出检测表格……",
            [=]
            {
                std::ostringstream stream;
                stream << "\xEF\xBB\xBF时间,图像,目标数,总面积px2\r\n";
                for (const auto& record : records)
                {
                    stream << Csv(record.at("Time").get<std::string>()) << ','
                           << Csv(record.at("Source").get<std::string>()) << ','
                           << record.at("Count") << ',' << record.at("TotalArea") << "\r\n";
                }
                AtomicWrite(path, stream.str());
            }
        );
    }

    void MainWindow::ExportLog()
    {
        if (logPath_.empty() || !fs::exists(logPath_))
        {
            status_.Text(L"当前没有自动运行日志。");
            return;
        }
        const auto path = PickSave(L"*.jsonl", L"jsonl", L"自动识别日志.jsonl");
        if (!path.empty())
        {
            const auto source = logPath_;
            RunBackground(
                L"正在导出完整日志……",
                [=]
                {
                    if (fs::absolute(source) != fs::absolute(path))
                    {
                        fs::copy_file(source, path, fs::copy_options::overwrite_existing);
                    }
                }
            );
        }
    }

    void MainWindow::ShowStatistics()
    {
        std::int64_t count = 0;
        double area = 0;
        for (const auto& record : manualRecords_)
        {
            count += record.at("Count").get<std::int64_t>();
            area += record.at("TotalArea").get<double>();
        }
        Message(
            L"会话检测统计",
            L"检测次数：" + std::to_wstring(manualRecords_.size()) + L"\n目标总数："
                + std::to_wstring(count) + L"\n累计面积：" + std::to_wstring(area) + L" px²"
        );
    }

    void MainWindow::RegisterShortcuts()
    {
        using winrt::Windows::System::VirtualKey;
        using winrt::Windows::System::VirtualKeyModifiers;
        const auto control = VirtualKeyModifiers::Control;
        const auto shift = VirtualKeyModifiers::Shift;
        const auto add = [&](VirtualKey key,
                             VirtualKeyModifiers modifiers,
                             std::function<void()> action,
                             bool requireIdle = true)
        {
            Input::KeyboardAccelerator accelerator;
            accelerator.Key(key);
            accelerator.Modifiers(modifiers);
            accelerator.Invoked(
                [this, action, requireIdle](const auto&, const auto& args)
                {
                    args.Handled(true);
                    if (closing_ || dialogOpen_ || (requireIdle && !CanProcess(false)))
                    {
                        return;
                    }
                    try
                    {
                        action();
                    }
                    catch (const std::exception& error)
                    {
                        ShowError(error.what());
                    }
                    catch (const winrt::hresult_error& error)
                    {
                        ShowError(winrt::to_string(error.message()));
                    }
                }
            );
            root_.KeyboardAccelerators().Append(accelerator);
        };
        add(VirtualKey::O,
            control,
            [this]
            {
                ImportImages();
            });
        add(VirtualKey::O,
            control | shift,
            [this]
            {
                ImportFolder();
            });
        add(VirtualKey::S,
            control,
            [this]
            {
                SaveImage();
            });
        add(
            VirtualKey::W,
            control,
            [this]
            {
                CloseImage();
            },
            false
        );
        add(VirtualKey::Y,
            control,
            [this]
            {
                RunYolo();
            });
        add(VirtualKey::I,
            control | shift,
            [this]
            {
                ImportImages();
            });
        add(VirtualKey::D,
            control,
            [this]
            {
                ProcessImage(Operation::Detect);
            });
        add(VirtualKey::R,
            control,
            [this]
            {
                ProcessImage(Operation::Original);
            });
        add(VirtualKey::F5,
            VirtualKeyModifiers::None,
            [this]
            {
                StartPreview();
            });
        add(
            VirtualKey::F5,
            shift,
            [this]
            {
                StopDevices();
            },
            false
        );
        add(
            VirtualKey::F6,
            VirtualKeyModifiers::None,
            [this]
            {
                SampleFrame();
            },
            false
        );
        add(
            VirtualKey::Escape,
            VirtualKeyModifiers::None,
            [this]
            {
                StopDevices();
            },
            false
        );
        add(
            VirtualKey::Number0,
            control,
            [this]
            {
                SetFit(true);
            },
            false
        );
        add(
            VirtualKey::Number1,
            control,
            [this]
            {
                SetFit(false);
            },
            false
        );
        add(VirtualKey::L,
            control,
            [this]
            {
                NavigateFeature(L"workspace");
                imageFocusToggle_.IsChecked(false);
                workspaceTabs_.SelectedIndex(1);
                search_.Focus(FocusState::Programmatic);
            });
        add(VirtualKey::E,
            control | shift,
            [this]
            {
                ExportCsv();
            });
        add(
            VirtualKey::F1,
            VirtualKeyModifiers::None,
            [this]
            {
                NavigateFeature(L"help");
            },
            false
        );
    }
}
