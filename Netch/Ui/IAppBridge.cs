using Netch.Enums;
using Netch.Interfaces;
using Netch.Models;
using Netch.Models.Modes;

namespace Netch.Ui;

/// <summary>
///     Everything the modern interface can read or do. Implemented by <see cref="Forms.MainForm" />, which forwards each
///     call to the handler the classic window used, so no proxy, mode or configuration logic lives in the UI layer.
/// </summary>
public interface IAppBridge
{
    /// <summary>Servers, modes, profiles, selection or connection state changed.</summary>
    event EventHandler? Changed;

    /// <summary>Status text, HTTP latency or NAT type changed without altering servers/modes/profiles.</summary>
    event EventHandler? TelemetryChanged;

    /// <summary>Host window maximized/restored state changed.</summary>
    event EventHandler? WindowStateChanged;

    /// <summary>Total bytes moved through the proxy so far (raised about once a second while connected).</summary>
    event Action<ulong>? BandwidthSampled;

    bool IsWindowMaximized { get; }

    State State { get; }

    bool IsBusy { get; }

    string StatusLine { get; }

    string HttpStatus { get; }

    string NatStatus { get; }

    string TrafficUsed { get; }

    string TrafficSpeed { get; }

    IReadOnlyList<Server> Servers { get; }

    Server? CurrentServer { get; set; }

    IReadOnlyList<Mode> Modes { get; }

    Mode? CurrentMode { get; set; }

    IReadOnlyList<IServerUtil> ServerTypes { get; }

    /// <summary>Profile slots in order; a null entry is an empty slot.</summary>
    IReadOnlyList<Profile?> ProfileSlots { get; }

    void ToggleConnection();

    void ActivateProfile(int index);

    void SaveProfile(int index, string name);

    void ClearProfile(int index);

    void AddServer(IServerUtil type);

    void ImportServersFromClipboard();

    void EditServer(Server server);

    void DeleteServers(IReadOnlyCollection<Server> servers);

    void CopyShareLink(Server server, bool netchLink);

    Task TestServersAsync(IReadOnlyCollection<Server>? servers);

    void ManageSubscriptions();

    void UpdateSubscriptions(bool useProxy);

    void ReloadServers();

    void ApplyLanguage(string language);

    void RefreshProfiles();

    void CreateProcessMode();

    void CreateRouteMode();

    void EditMode(Mode mode);

    void DeleteMode(Mode mode);

    void ReloadModes();

    void TestHttp();

    void TestNat();

    void OpenSettings(int tab);

    void OpenGlobalBypassIPs();

    void OpenAbout();

    void CheckForUpdate();

    void OpenDirectory();

    void CleanDnsCache();

    void UninstallService();

    void RemoveFirewallRules();

    void ToggleConsole();

    void OpenUrl(string url);

    void MinimizeWindow();

    void ToggleMaximizeWindow();

    void CloseWindow();

    void BeginWindowDrag();

    void Exit();
}
