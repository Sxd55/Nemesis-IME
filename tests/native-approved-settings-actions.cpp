// Include the legacy-compatible standalone settings entry to exercise its real
// action/config adapter. Never calls LoadConfig, wWinMain or installer functions.
#include "../tip_settings.cpp"
#include <cassert>
#include <filesystem>
#include <iostream>

int wmain(){
    const auto directory=std::filesystem::absolute(L"artifacts/settings-native/fixtures");
    std::filesystem::create_directories(directory);
    g_iniPath=(directory/L"settings.ini").wstring();g_dataDir=directory.wstring();
    {std::ofstream output(g_iniPath);output<<"font_size=14\nsmart_punct=1\n";}
    g_cfg=AppConfig{};g_cfg.style=17;g_settingsInitial=false;
    g_updates.Initialize(g_iniPath,MNEMOSYNE_VERSION);assert(!g_updates.GetSnapshot().busy);
    assert(g_updates.SetRepository(L"https://github.com/example/mnemosyne"));
    assert(g_updates.SetAutomatic(true)); // Does not request until MaybeCheckAutomatic.
    assert(!g_updates.GetSnapshot().busy);
    assert(SaveConfig());
    {std::ifstream input(g_iniPath);std::string saved((std::istreambuf_iterator<char>(input)),{});
        assert(saved.find("[updates]")!=std::string::npos);
        assert(saved.find("automatic=1")!=std::string::npos);
        assert(saved.find("example/mnemosyne")!=std::string::npos);
        assert(saved.find("smart_punct=1")!=std::string::npos);
    }
    for(int i=0;i<4;++i){g_scrollY=500;assert(HandleApprovedAction(nullptr,mnsettings::NavAppearance+i));assert(g_settingsView.section==i&&g_scrollY==0);}
    for(int id:mnsettings::kPresetIds){assert(HandleApprovedAction(nullptr,mnsettings::PresetBase+id));assert(g_cfg.style==id);}
    {std::ifstream input(g_iniPath);std::string saved((std::istreambuf_iterator<char>(input)),{});assert(saved.find("style=34")!=std::string::npos);}
    assert(HandleApprovedAction(nullptr,mnsettings::PresetBase+35)&&g_cfg.style==35);
    {std::ifstream input(g_iniPath);std::string saved((std::istreambuf_iterator<char>(input)),{});assert(saved.find("style=35")!=std::string::npos);}
    const auto valid=g_cfg.style;assert(HandleApprovedAction(nullptr,mnsettings::PresetBase+12));assert(g_cfg.style==valid);
    for(int i=0;i<100;++i)HandleApprovedAction(nullptr,mnsettings::FontPlus);assert(g_cfg.fontSize==36);
    for(int i=0;i<100;++i)HandleApprovedAction(nullptr,mnsettings::FontMinus);assert(g_cfg.fontSize==14);
    g_cfg.fontSize=25;HandleApprovedAction(nullptr,mnsettings::FontReset);assert(g_cfg.fontSize==14&&g_cfg.smartPunct);
    assert(g_updates.SetAutomatic(false));assert(!g_updates.GetSnapshot().busy);g_updates.Shutdown();
    std::cout<<"PASS: real settings adapter navigation, 10 preset actions, invalid legacy style, 14-36 font bounds, default punctuation and full config preserves [updates]. No real configuration or memory read.\n";
}
