#include "MainWindow.h"

#include <shellapi.h>

namespace DigitalTwin::UI
{
    using namespace winrt::Microsoft::UI::Xaml::Markup;
    using namespace winrt::Microsoft::UI::Xaml::XamlTypeInfo;

    class App : public ApplicationT<App, IXamlMetadataProvider>
    {
      public:
        App(bool smoke, fs::path verificationDirectory)
            : smoke_(smoke), verificationDirectory_(std::move(verificationDirectory))
        {
            UnhandledException(
                [](const auto&, const UnhandledExceptionEventArgs& args)
                {
                    OutputDebugStringW(args.Message().c_str());
                }
            );
        }

        void OnLaunched(const LaunchActivatedEventArgs&)
        {
            Resources().MergedDictionaries().Append(XamlControlsResources());
            window_ = std::make_shared<MainWindow>(smoke_, verificationDirectory_);
            window_->Initialize();
            window_->Activate();
        }

        IXamlType GetXamlType(const winrt::Windows::UI::Xaml::Interop::TypeName& type)
        {
            return provider_.GetXamlType(type);
        }

        IXamlType GetXamlType(const winrt::hstring& name)
        {
            return provider_.GetXamlType(name);
        }

        winrt::com_array<XmlnsDefinition> GetXmlnsDefinitions()
        {
            return provider_.GetXmlnsDefinitions();
        }

      private:
        XamlControlsXamlMetaDataProvider provider_;
        std::shared_ptr<MainWindow> window_;
        bool smoke_;
        fs::path verificationDirectory_;
    };
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    using namespace DigitalTwin;
    try
    {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        int count = 0;
        auto arguments = CommandLineToArgvW(GetCommandLineW(), &count);
        bool smoke = false;
        fs::path verificationDirectory = fs::current_path() / L"artifacts" / L"verification-cpp";
        for (int index = 1; index < count; ++index)
        {
            if (std::wstring_view(arguments[index]) == L"--smoke")
            {
                smoke = true;
            }
            else if (
                std::wstring_view(arguments[index]) == L"--verification-dir" && index + 1 < count
            )
            {
                verificationDirectory = arguments[++index];
            }
        }
        LocalFree(arguments);
        UI::Application::Start(
            [=](const auto&)
            {
                winrt::make<UI::App>(smoke, verificationDirectory);
            }
        );
        return 0;
    }
    catch (const winrt::hresult_error& error)
    {
        MessageBoxW(nullptr, error.message().c_str(), L"WinUI C++ 启动失败", MB_ICONERROR);
    }
    catch (const std::exception& error)
    {
        MessageBoxW(nullptr, Wide(error.what()).c_str(), L"C++ 启动失败", MB_ICONERROR);
    }
    return 1;
}
