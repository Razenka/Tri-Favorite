
#ifndef NOMINMAX
#    define NOMINMAX
#endif

#include <SKSE/SKSE.h>
#include <RE/Skyrim.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <vector>

#include <Windows.h>

#include "DIII_API.h"
#include "TriFavoriteLog.h"
#include "TriFavoriteRedMenuFilter.h"

#ifndef TRI_FAVORITE_VERSION
#    define TRI_FAVORITE_VERSION "1.0.0"
#endif

namespace TriFavorite
{
    enum class Mode : std::uint8_t
    {
        None  = 0,
        White = 1,
        Red   = 2,
        Green = 3
    };

    struct Favorite
    {
        RE::FormID formID;
        std::uint8_t mode;
    };

    constexpr std::uint32_t SERIALIZATION_ID = 'TRIF';
    constexpr std::uint32_t RECORD_TYPE = 'FAVR';
    constexpr std::uint32_t VERSION = 1;

    std::unordered_map<RE::FormID, Mode> favorites;
    std::mutex favoritesMutex;
    bool protectionHooksInstalled = false;
    bool diiiApiDetected = false;
    bool uiEnvironmentLogged = false;

    void LogUIEnvironment()
    {
        if (uiEnvironmentLogged)
            return;
        uiEnvironmentLogged = true;

        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        if (!dataHandler) {
            TriFavorite::Log::warn("TriFavorite: DataHandler unavailable; loaded-plugin scan skipped");
        } else {
            const auto* skyUI = dataHandler->LookupLoadedModByName("SkyUI_SE.esp");
            if (!skyUI)
                skyUI = dataHandler->LookupLoadedModByName("SkyUI.esp");

            TriFavorite::Log::info("SkyUI: {}", skyUI ? "Detected" : "Not detected");
            TriFavorite::Log::info("SkyUI version: Unknown (plugin file presence only)");

            // Compact list of loaded ESP/ESM/ESL names likely relevant to UI/HUD behavior.
            constexpr std::array<std::string_view, 11> UI_KEYWORDS{
                "hud", "skyui", "interface", "inventory", "favorite", "widget",
                "menu", "icon", "mcm", "diii", "immersive"
            };
            std::string relevantPlugins;
            std::size_t relevantCount = 0;
            constexpr std::size_t MAX_RELEVANT_PLUGINS = 30;

            const auto appendRelevantPlugin = [&](const char* filename) {
                if (!filename || relevantCount >= MAX_RELEVANT_PLUGINS)
                    return;

                std::string pluginName = filename;
                std::string lowerName = pluginName;
                std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                const bool relevant = std::any_of(UI_KEYWORDS.begin(), UI_KEYWORDS.end(),
                    [&lowerName](std::string_view keyword) { return lowerName.find(keyword) != std::string::npos; });
                if (!relevant)
                    return;

                if (!relevantPlugins.empty())
                    relevantPlugins += "; ";
                relevantPlugins += pluginName;
                ++relevantCount;
            };

            const auto loadedModCount = dataHandler->GetLoadedModCount();
            auto** loadedMods = dataHandler->GetLoadedMods();
            for (std::size_t i = 0; i < loadedModCount && relevantCount < MAX_RELEVANT_PLUGINS; ++i) {
                auto* loadedMod = loadedMods ? loadedMods[i] : nullptr;
                if (loadedMod)
                    appendRelevantPlugin(loadedMod->fileName);
            }

            const auto loadedLightModCount = dataHandler->GetLoadedLightModCount();
            auto** loadedLightMods = dataHandler->GetLoadedLightMods();
            for (std::size_t i = 0; i < loadedLightModCount && relevantCount < MAX_RELEVANT_PLUGINS; ++i) {
                auto* loadedLightMod = loadedLightMods ? loadedLightMods[i] : nullptr;
                if (loadedLightMod)
                    appendRelevantPlugin(loadedLightMod->fileName);
            }

            const std::string relevantList = relevantPlugins.empty() ? "None matched" : relevantPlugins;
            TriFavorite::Log::info("Relevant loaded UI/HUD plugins (ESP/ESM/ESL, max {}): {}",
                MAX_RELEVANT_PLUGINS, relevantList);
        }

        // Record DLL filenames visible in Data/SKSE/Plugins (not guaranteed to be loaded), with a hard cap.
        wchar_t executablePath[32768]{};
        constexpr auto EXECUTABLE_PATH_CAPACITY = sizeof(executablePath) / sizeof(executablePath[0]);
        const auto pathLength = GetModuleFileNameW(nullptr, executablePath, static_cast<DWORD>(EXECUTABLE_PATH_CAPACITY));
        if (pathLength == 0 || pathLength >= EXECUTABLE_PATH_CAPACITY) {
            TriFavorite::Log::warn("TriFavorite: Could not locate game directory for SKSE plugin inventory");
            return;
        }

        try {
            const auto pluginDirectory = std::filesystem::path(executablePath).parent_path() / "Data" / "SKSE" / "Plugins";
            if (!std::filesystem::exists(pluginDirectory)) {
                TriFavorite::Log::info("SKSE plugin inventory: directory not found");
                return;
            }

            std::string pluginNames;
            std::size_t count = 0;
            bool truncated = false;
            constexpr std::size_t MAX_PLUGIN_NAMES = 50;
            for (const auto& file : std::filesystem::directory_iterator(pluginDirectory)) {
                if (!file.is_regular_file())
                    continue;
                auto extension = file.path().extension().string();
                std::transform(extension.begin(), extension.end(), extension.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (extension != ".dll")
                    continue;
                if (count >= MAX_PLUGIN_NAMES) {
                    truncated = true;
                    break;
                }
                if (!pluginNames.empty())
                    pluginNames += "; ";
                pluginNames += file.path().filename().string();
                ++count;
            }

            const std::string pluginList = pluginNames.empty() ? "None found" : pluginNames;
            TriFavorite::Log::info("DLL files visible in Data/SKSE/Plugins (max {}{}): {}", MAX_PLUGIN_NAMES,
                truncated ? "+" : "", pluginList);
        } catch (const std::filesystem::filesystem_error&) {
            TriFavorite::Log::warn("TriFavorite: SKSE plugin inventory scan failed");
        }
    }

    Mode NextMode(Mode mode)
    {
        switch (mode)
        {
        case Mode::None:
            return Mode::White;

        case Mode::White:
            return Mode::Red;

        case Mode::Red:
            return Mode::Green;

        case Mode::Green:
        default:
            return Mode::None;
        }
    }

    Mode GetMode(RE::FormID formID); // forward declaration

    // Shared protection rules for action hooks.
    // These predicates define the behavior; actual SKSE hooks are installed separately.
    bool IsProtected(Mode mode)
    {
        return mode == Mode::Red || mode == Mode::Green;
    }

    bool ShouldBlockBarter(RE::FormID formID)
    {
        return IsProtected(GetMode(formID));
    }

    bool IsTriFavorite(Mode mode)
    {
        return mode == Mode::White || mode == Mode::Red || mode == Mode::Green;
    }

    bool ShouldBlockDrop(RE::FormID formID)
    {
        // White, Red and Green protect against dropping.
        return IsTriFavorite(GetMode(formID));
    }

    bool ShouldBlockDisarm(RE::FormID formID)
    {
        // White, Red and Green protect against disarming.
        return IsTriFavorite(GetMode(formID));
    }


    // First protection-hook batch: barter, drop and disarm.
    // The original game check is preserved; Tri-Favorite adds its mode-based
    // protection only when the original check did not already block the item.
#if defined(SKYRIM_AE)
#    define TRI_FAVORITE_OFFSET(se, ae) ae
#else
#    define TRI_FAVORITE_OFFSET(se, ae) se
#endif

    template <class Tag>
    struct ModeProtectionHook
    {
        static bool thunk(RE::InventoryEntryData* entry)
        {
            bool result = func(entry);
            if (!result && entry && entry->object) {
                result = Tag::ShouldProtect(entry->object->GetFormID());
            }
            return result;
        }

        static inline REL::Relocation<decltype(thunk)> func;
    };

    struct BarterProtectionTag
    {
        static bool ShouldProtect(RE::FormID formID)
        {
            return ShouldBlockBarter(formID);
        }
    };

#if defined(SKYRIM_AE)
    struct BarterProtectionAEHook
    {
        static bool thunk(RE::InventoryEntryData* entry)
        {
            bool result = func(entry);
            if (!result && entry && entry->object)
                result = BarterProtectionTag::ShouldProtect(entry->object->GetFormID());
            return result;
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
#endif

    struct DropProtectionTag
    {
        static bool ShouldProtect(RE::FormID formID)
        {
            return ShouldBlockDrop(formID);
        }
    };

    bool ShouldHideDisenchant(RE::FormID formID); // forward declaration

    struct DisarmProtectionTag
    {
        static bool ShouldProtect(RE::FormID formID)
        {
            return ShouldBlockDisarm(formID);
        }
    };

    struct DisenchantProtectionTag
    {
        static bool ShouldProtect(RE::FormID formID)
        {
            return ShouldHideDisenchant(formID);
        }
    };

    void InstallProtectionHooks()
    {
        if (protectionHooksInstalled) {
            TriFavorite::Log::warn("TriFavorite: Protection hooks already installed; skipping");
            return;
        }

        auto& trampoline = SKSE::GetTrampoline();

        // Barter menu item protection.
        REL::Relocation<std::uintptr_t> barterSite{
            RELOCATION_ID(50061, 51001), TRI_FAVORITE_OFFSET(0x25, 0x2B)
        };
        ModeProtectionHook<BarterProtectionTag>::func =
            trampoline.write_call<5>(
                barterSite.address(),
                ModeProtectionHook<BarterProtectionTag>::thunk);

#if defined(SKYRIM_AE)
        // Additional AE barter filter call site.
        REL::Relocation<std::uintptr_t> barterSiteAE{ REL::ID(50960), 0x1DF };
        BarterProtectionAEHook::func =
            trampoline.write_call<5>(barterSiteAE.address(), BarterProtectionAEHook::thunk);
#endif

        // Prevent dropping protected Red/Green items.
        REL::Relocation<std::uintptr_t> dropSite{
            RELOCATION_ID(50978, 51857), TRI_FAVORITE_OFFSET(0x38, 0x34)
        };
        ModeProtectionHook<DropProtectionTag>::func =
            trampoline.write_call<5>(
                dropSite.address(),
                ModeProtectionHook<DropProtectionTag>::thunk);

        // Prevent disarming protected Red/Green items.
        REL::Relocation<std::uintptr_t> disarmSite{
            RELOCATION_ID(36523, 37523), TRI_FAVORITE_OFFSET(0x71, 0x70)
        };
        ModeProtectionHook<DisarmProtectionTag>::func =
            trampoline.write_call<5>(
                disarmSite.address(),
                ModeProtectionHook<DisarmProtectionTag>::thunk);

        // Hide Red/Green items from the disenchanting list.
        REL::Relocation<std::uintptr_t> disenchantSite{
            RELOCATION_ID(50454, 51359), TRI_FAVORITE_OFFSET(0x133, 0x140)
        };
        ModeProtectionHook<DisenchantProtectionTag>::func =
            trampoline.write_call<5>(
                disenchantSite.address(),
                ModeProtectionHook<DisenchantProtectionTag>::thunk);

        protectionHooksInstalled = true;
        TriFavorite::Log::info("TriFavorite: Barter, Drop, Disarm and Disenchant protection hooks installed");
    }

#undef TRI_FAVORITE_OFFSET

    bool ShouldHideDisenchant(RE::FormID formID)
    {
        return IsProtected(GetMode(formID));
    }

    const char* ModeName(Mode mode)
    {
        switch (mode)
        {
        case Mode::None:  return "None";
        case Mode::White: return "White";
        case Mode::Red:   return "Red";
        case Mode::Green: return "Green";
        default:          return "Unknown";
        }
    }

    Mode GetMode(RE::FormID formID)
    {
        std::scoped_lock lock(favoritesMutex);

        auto it = favorites.find(formID);

        if (it == favorites.end())
            return Mode::None;

        return it->second;
    }

    Mode CycleMode(RE::FormID formID)
    {
        if (formID == 0)
            return Mode::None;

        std::scoped_lock lock(favoritesMutex);

        Mode current = Mode::None;

        auto it = favorites.find(formID);

        if (it != favorites.end())
            current = it->second;

        Mode next = NextMode(current);

        if (next == Mode::None)
            favorites.erase(formID);
        else
            favorites[formID] = next;

        return next;
    }

    void Clear()
    {
        std::scoped_lock lock(favoritesMutex);
        favorites.clear();
    }

    void Save(SKSE::SerializationInterface* serialization)
    {
        if (!serialization)
            return;

        std::vector<Favorite> records;

        {
            std::scoped_lock lock(favoritesMutex);

            for (const auto& [formID, mode] : favorites)
            {
                if (formID != 0 && mode != Mode::None)
                {
                    records.push_back({
                        formID,
                        static_cast<std::uint8_t>(mode)
                    });
                }
            }
        }

        if (!serialization->OpenRecord(RECORD_TYPE, VERSION))
        {
            TriFavorite::Log::error("TriFavorite: Could not open save record");
            return;
        }

        std::uint32_t count =
            static_cast<std::uint32_t>(records.size());

        if (!serialization->WriteRecordData(count))
        {
            TriFavorite::Log::error("TriFavorite: Could not write record count");
            return;
        }

        if (count > 0)
        {
            auto size = static_cast<std::uint32_t>(
                records.size() * sizeof(Favorite));

            if (!serialization->WriteRecordData(
                    records.data(), size))
            {
                TriFavorite::Log::error("TriFavorite: Could not write favorites");
            }
        }

        TriFavorite::Log::info("TriFavorite: Saved {} favorites", count);
    }

    void Load(SKSE::SerializationInterface* serialization)
    {
        if (!serialization)
            return;

        Clear();

        std::uint32_t type;
        std::uint32_t version;
        std::uint32_t length;

        while (serialization->GetNextRecordInfo(
            type, version, length))
        {
            if (type != RECORD_TYPE)
                continue;

            if (version > VERSION)
            {
                TriFavorite::Log::warn(
                    "TriFavorite: Unsupported save record version");
                continue;
            }

            std::uint32_t count = 0;

            if (!serialization->ReadRecordData(count))
            {
                TriFavorite::Log::error(
                    "TriFavorite: Could not read record count");
                continue;
            }

            if (count > 100000)
            {
                TriFavorite::Log::error(
                    "TriFavorite: Invalid favorite count");
                continue;
            }

            std::vector<Favorite> records(count);

            if (count > 0)
            {
                auto size = static_cast<std::uint32_t>(
                    count * sizeof(Favorite));

                if (!serialization->ReadRecordData(
                        records.data(), size))
                {
                    TriFavorite::Log::error(
                        "TriFavorite: Could not read favorites");
                    continue;
                }
            }

            std::scoped_lock lock(favoritesMutex);

            for (const auto& record : records)
            {
                if (record.formID == 0)
                    continue;

                if (record.mode < 1 || record.mode > 3)
                    continue;

                RE::FormID newFormID = 0;

                if (serialization->ResolveFormID(
                        record.formID, newFormID))
                {
                    favorites[newFormID] =
                        static_cast<Mode>(record.mode);
                }
            }
        }

        TriFavorite::Log::info(
            "TriFavorite: Favorites loaded");
    }

    void Revert(SKSE::SerializationInterface*)
    {
        Clear();
        TriFavorite::Log::info("TriFavorite: State reset");
    }

    RE::FormID GetSelectedInventoryFormID()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui || !ui->IsMenuOpen("InventoryMenu"))
            return 0;

        auto movie = ui->GetMovieView("InventoryMenu");
        if (!movie)
            return 0;

        RE::GFxValue selectedEntry;
        if (!movie->GetVariable(
                &selectedEntry,
                "_root.Menu_mc.inventoryLists.itemList.selectedEntry") ||
            !selectedEntry.IsObject())
        {
            return 0;
        }

        RE::GFxValue formIDValue;
        if (!selectedEntry.GetMember("formId", &formIDValue) || !formIDValue.IsNumber())
        {
            TriFavorite::Log::warn("TriFavorite: selectedEntry has no numeric formId");
            return 0;
        }

        const auto formID = static_cast<RE::FormID>(formIDValue.GetUInt());
        return formID;
    }

    bool SyncVanillaFavorite(RE::FormID formID, Mode mode)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || formID == 0)
            return false;

        auto* changes = player->GetInventoryChanges();
        if (!changes || !changes->entryList)
            return false;

        RE::InventoryEntryData* targetEntry = nullptr;
        for (auto* entry : *changes->entryList)
        {
            if (entry && entry->object && entry->object->GetFormID() == formID)
            {
                targetEntry = entry;
                break;
            }
        }

        if (!targetEntry)
        {
            TriFavorite::Log::warn("TriFavorite: Could not find inventory entry for {}", formID);
            return false;
        }

        const bool shouldBeFavorite = (mode != Mode::None);
        const bool currentlyFavorite = targetEntry->IsFavorited();



        if (shouldBeFavorite && !currentlyFavorite)
        {
            changes->SetFavorite(targetEntry, nullptr);
        }
        else if (!shouldBeFavorite && currentlyFavorite)
        {
            changes->RemoveFavorite(targetEntry, nullptr);
        }

        return true;
    }





    // Forward declaration: implementation is below QueueVanillaSyncOnUIThread.
    bool ApplySelectedFavoriteColor(RE::FormID formID, Mode mode);

    // Synchronize Vanilla favorite state on the UI thread.
    // Red is now a Vanilla favorite too; its visibility is handled by the favorites-menu filter.
    void QueueVanillaSyncOnUIThread(RE::FormID formID, Mode expectedMode)
    {
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks || formID == 0) {
            TriFavorite::Log::warn("TriFavorite: UI task interface unavailable; sync not queued");
            return;
        }

        tasks->AddUITask([formID, expectedMode]() {
            const bool success = SyncVanillaFavorite(formID, expectedMode);
            if (!success)
                TriFavorite::Log::warn("TriFavorite: Vanilla favorite sync failed for FormID={} mode={}", formID, ModeName(expectedMode));

            const bool iconApplied = ApplySelectedFavoriteColor(formID, expectedMode);
            if (!iconApplied)
                TriFavorite::Log::debug("TriFavorite: Immediate icon update not applicable for FormID={} mode={}", formID, ModeName(expectedMode));
        });
    }

    // Apply color and visibility to the selected favorite placeholder only.
    // Keep the change local: no child traversal and no timeline calls.
    bool ApplySelectedFavoriteColor(RE::FormID formID, Mode mode)
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui || formID == 0 || !ui->IsMenuOpen("InventoryMenu"))
            return false;

        auto movie = ui->GetMovieView("InventoryMenu");
        if (!movie)
            return false;

        // Refresh: SkyUI BasicList exposes requestInvalidate(),
        // which asks the list to re-run its data processors and rebuild clips.
        // Invoke it on the actual itemList object before applying our tint.
        RE::GFxValue itemList;
        const bool itemListFound = movie->GetVariable(&itemList,
            "_root.Menu_mc.inventoryLists.itemList") && itemList.IsObject();
        bool invalidateRequested = false;
        if (itemListFound) {
            invalidateRequested = itemList.Invoke("requestInvalidate", nullptr);
        }

        RE::GFxValue selectedEntry;
        if (!movie->GetVariable(&selectedEntry,
            "_root.Menu_mc.inventoryLists.itemList.selectedEntry") ||
            !selectedEntry.IsObject())
            return false;

        RE::GFxValue entryFormID;
        if (!selectedEntry.GetMember("formId", &entryFormID) ||
            !entryFormID.IsNumber() ||
            static_cast<RE::FormID>(entryFormID.GetUInt()) != formID)
            return false;

        RE::GFxValue selectedClip;
        if (!movie->GetVariable(&selectedClip,
            "_root.Menu_mc.inventoryLists.itemList.selectedClip") ||
            !selectedClip.IsObject())
            return false;

        RE::GFxValue favoriteIcon;
        if (!selectedClip.GetMember("favoriteIcon", &favoriteIcon) ||
            !favoriteIcon.IsDisplayObject())
            return false;

        // Explicitly show/hide the placeholder so Red can display while the
        // vanilla favorite flag is off, and None removes the marker entirely.
        RE::GFxValue::DisplayInfo info;
        if (favoriteIcon.GetDisplayInfo(&info)) {
            info.SetVisible(mode != Mode::None);
            favoriteIcon.SetDisplayInfo(info);
        }

        std::uint32_t rgb = 0xFFFFFF;
        switch (mode) {
        case Mode::Red:   rgb = 0xE53935; break;
        case Mode::Green: rgb = 0x43A047; break;
        case Mode::White: rgb = 0xFFFFFF; break;
        case Mode::None: rgb = 0xFFFFFF; break;
        }

        // Solid RGB tint: zero the multipliers and set the color channels.
        RE::GRenderer::Cxform cx{};
        cx.matrix[0][0] = 0.0f;
        cx.matrix[1][0] = 0.0f;
        cx.matrix[2][0] = 0.0f;
        cx.matrix[0][1] = static_cast<float>((rgb >> 16) & 0xFF);
        cx.matrix[1][1] = static_cast<float>((rgb >> 8) & 0xFF);
        cx.matrix[2][1] = static_cast<float>(rgb & 0xFF);
        favoriteIcon.SetCxform(cx);

        return true;
    }


    // Bounded UI-thread retries: the Favorites menu-open event can fire
    // before its list processor is ready. Retry a small fixed number of times.
    constexpr std::uint8_t FAVORITES_FILTER_ATTEMPTS = 10;

    void QueueFavoritesFilterInstallAttempt(std::uint8_t attemptsRemaining)
    {
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks || attemptsRemaining == 0)
            return;

        tasks->AddUITask([attemptsRemaining]() {
            auto* ui = RE::UI::GetSingleton();
            if (!ui || !ui->IsMenuOpen("FavoritesMenu")) {
                TriFavorite::Log::debug("TriFavorite: FavoritesMenu not open; filter attempt skipped");
                return;
            }

            auto movie = ui->GetMovieView("FavoritesMenu");
            const bool installed = movie && TriFavorite::RedMenuFilter::InstallFavoritesFilter(movie.get());
            if (installed)
                return;

            if (attemptsRemaining == 1) {
                TriFavorite::Log::warn("TriFavorite: Favorites filter installation failed after retries");
                return;
            }
            QueueFavoritesFilterInstallAttempt(static_cast<std::uint8_t>(attemptsRemaining - 1));
        });
    }

    // Restore after Skyrim has finished the menu-open callback.
    // AddUITask runs on the UI thread, avoiding Scaleform access from InputSink.
    class MenuOpenSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(
            const RE::MenuOpenCloseEvent* event,
            RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (!event || !event->opening)
                return RE::BSEventNotifyControl::kContinue;

            if (event->menuName == "FavoritesMenu") {
                QueueFavoritesFilterInstallAttempt(FAVORITES_FILTER_ATTEMPTS);
                return RE::BSEventNotifyControl::kContinue;
            }

            return RE::BSEventNotifyControl::kContinue;
        }

        static MenuOpenSink* GetSingleton()
        {
            static MenuOpenSink singleton;
            return std::addressof(singleton);
        }
    };

    class InputSink final : public RE::BSTEventSink<RE::InputEvent*>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(
            RE::InputEvent* const* events,
            RE::BSTEventSource<RE::InputEvent*>*) override
        {
            if (!events || !*events)
                return RE::BSEventNotifyControl::kContinue;

            static bool fKeyWasHandled = false;

            for (auto* event = *events; event; event = event->next)
            {
                if (event->GetEventType() != RE::INPUT_EVENT_TYPE::kButton)
                    continue;

                auto* button = event->AsButtonEvent();
                if (!button)
                    continue;

                if (button->GetDevice() != RE::INPUT_DEVICE::kKeyboard)
                    continue;

                // F key = DirectInput scan code 33
                if (button->GetIDCode() != 33)
                    continue;

                if (!button->IsDown())
                {
                    fKeyWasHandled = false;
                    continue;
                }

                auto* ui = RE::UI::GetSingleton();
                if (!ui || !ui->IsMenuOpen("InventoryMenu"))
                    continue;

                // Let Skyrim's normal favorite action run. We cycle Tri mode,
                // then reconcile the vanilla favorite state on the UI task.
                if (fKeyWasHandled)
                    continue;

                fKeyWasHandled = true;

                const RE::FormID selectedFormID = GetSelectedInventoryFormID();
                if (selectedFormID == 0)
                    continue;

                const Mode newMode = CycleMode(selectedFormID);
                TriFavorite::Log::info(
                    "TriFavorite: FormID {} changed to mode {}",
                    selectedFormID, ModeName(newMode));

                QueueVanillaSyncOnUIThread(selectedFormID, newMode);

            }

            // Do not stop propagation: Skyrim must perform its native favorite
            // action so the inventory UI receives its normal refresh pathway.
            return RE::BSEventNotifyControl::kContinue;
        }

        static InputSink* GetSingleton()
        {
            static InputSink singleton;
            return std::addressof(singleton);
        }
    };

    // DIII custom condition: read Tri-Favorite's per-form saved mode.
    class DIIIModeCondition final : public DIII::ICondition
    {
    public:
        explicit DIIIModeCondition(Mode expected) : expectedMode(expected) {}

        bool Match(RE::InventoryEntryData* entry) const override
        {
            if (!entry || !entry->object)
                return false;

            const auto formID = entry->object->GetFormID();
            return formID != 0 && GetMode(formID) == expectedMode;
        }

    private:
        Mode expectedMode;
    };

    void OnDIIIRegistration(SKSE::MessagingInterface::Message* message)
    {
        if (!message || message->type != DIII::kMessage_GetAPI || !message->data)
            return;

        auto* api = static_cast<DIII::IAPI*>(message->data);
        diiiApiDetected = true;
        const auto apiVersion = api->GetVersion();

        const bool whiteRegistered = api->RegisterCondition(
            "triFavoriteWhite",
            [](const Json::Value&, RE::FormType) -> std::unique_ptr<DIII::ICondition>
            { return std::make_unique<DIIIModeCondition>(Mode::White); });
        const bool redRegistered = api->RegisterCondition(
            "triFavoriteRed",
            [](const Json::Value&, RE::FormType) -> std::unique_ptr<DIII::ICondition>
            { return std::make_unique<DIIIModeCondition>(Mode::Red); });
        const bool greenRegistered = api->RegisterCondition(
            "triFavoriteGreen",
            [](const Json::Value&, RE::FormType) -> std::unique_ptr<DIII::ICondition>
            { return std::make_unique<DIIIModeCondition>(Mode::Green); });
        const bool noneRegistered = api->RegisterCondition(
            "triFavoriteNone",
            [](const Json::Value&, RE::FormType) -> std::unique_ptr<DIII::ICondition>
            { return std::make_unique<DIIIModeCondition>(Mode::None); });

        TriFavorite::Log::info(
            "TriFavorite: DIII API version={} conditions White={} Red={} Green={} None={}",
            apiVersion, whiteRegistered, redRegistered, greenRegistered, noneRegistered);
    }

    void RegisterDIIIListener()
    {
        DIII::ListenForRegistration(OnDIIIRegistration);
        TriFavorite::Log::info("TriFavorite: DIII registration listener installed (optional integration)");
    }

    void OnSKSEMessage(SKSE::MessagingInterface::Message* message)
    {
        if (!message)
            return;

        if (message->type == SKSE::MessagingInterface::kPostLoad)
        {
            InstallProtectionHooks();
            TriFavorite::Log::info("DIII: {}", diiiApiDetected ? "Detected" : "Not detected at post-load");
            return;
        }

        if (message->type == SKSE::MessagingInterface::kInputLoaded)
        {
            LogUIEnvironment();
            auto* inputManager = RE::BSInputDeviceManager::GetSingleton();

            if (inputManager)
            {
                inputManager->AddEventSink(InputSink::GetSingleton());

                TriFavorite::Log::info(
                    "TriFavorite: Input event sink registered");
            }

            auto* ui = RE::UI::GetSingleton();
            if (ui)
            {
                ui->AddEventSink(MenuOpenSink::GetSingleton());
                TriFavorite::Log::info("TriFavorite: Menu-open event sink registered");
            }
            else
            {
                TriFavorite::Log::warn("TriFavorite: UI singleton unavailable for menu sink registration");
            }
        }
    }
	
    void RegisterSerialization()
    {
        auto* serialization =
            SKSE::GetSerializationInterface();

        if (!serialization)
        {
            TriFavorite::Log::error(
                "TriFavorite: Serialization unavailable");
            return;
        }

        serialization->SetUniqueID(SERIALIZATION_ID);
        serialization->SetSaveCallback(Save);
        serialization->SetLoadCallback(Load);
        serialization->SetRevertCallback(Revert);

        TriFavorite::Log::info(
            "TriFavorite: Serialization registered");
    }
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* skse)
{
    if (!skse)
        return false;

    SKSE::Init(skse);
    SKSE::AllocTrampoline(8 * 14);

    const auto runtimeVersion = skse->RuntimeVersion().string();
    const auto skseVersionPacked = skse->SKSEVersion();
    const auto releaseIndex = skse->GetReleaseIndex();
    TriFavorite::Log::info("=== Tri-Favorite diagnostic log ===");
    TriFavorite::Log::info("Tri-Favorite Version: {}", TRI_FAVORITE_VERSION);
    TriFavorite::Log::info("Skyrim Runtime: {}", runtimeVersion);
    TriFavorite::Log::info("SKSE version (packed): {}; release index: {}", TriFavorite::Log::ToHex(skseVersionPacked), releaseIndex);
    TriFavorite::Log::info("Tri-Favorite: Plugin loading");
    TriFavorite::RegisterDIIIListener();

    TriFavorite::RegisterSerialization();

    auto* messaging = SKSE::GetMessagingInterface();

    if (messaging)
    {
        messaging->RegisterListener(
            TriFavorite::OnSKSEMessage);

        TriFavorite::Log::info(
            "TriFavorite: Messaging listener registered");
    }
    else
    {
        TriFavorite::Log::error(
            "TriFavorite: Messaging interface unavailable");
    }

    TriFavorite::Log::info(
        "TriFavorite: Initialization complete");

    return true;
}