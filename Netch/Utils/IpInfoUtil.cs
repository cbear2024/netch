using System.Net;
using System.Text.Json;
using Netch.Servers;

namespace Netch.Utils;

/// <summary>
///     Egress IP and country through the running proxy, with several public providers tried in order.
///     Ported from Hiddify's <c>ProxyRepository.getCurrentIpInfo</c>; used when the local GeoIP database is
///     missing or does not know the address.
/// </summary>
public static class IpInfoUtil
{
    public sealed record IpInfo(string Ip, string CountryCode);

    /// <summary>Providers that return JSON with the IP and an ISO country code, in the order Hiddify uses.</summary>
    public static readonly string[] Sources =
    {
        "https://ipwho.is/",
        "https://api.ip.sb/geoip/",
        "https://ipapi.co/json/",
        "https://ipinfo.io/json",
        "https://ifconfig.co/json"
    };

    private static readonly TimeSpan PerSourceTimeout = TimeSpan.FromSeconds(5);

    /// <summary>
    ///     Returns the egress IP info seen through <paramref name="socks5" />, or <c>null</c> when every provider fails.
    /// </summary>
    public static async Task<IpInfo?> GetAsync(SocksServer socks5, CancellationToken ct = default)
    {
        var proxy = new WebProxy($"socks5://{(socks5.Address == "0.0.0.0" ? "127.0.0.1" : socks5.Address)}:{socks5.Port}");
        if (!string.IsNullOrEmpty(socks5.Username))
            proxy.Credentials = new NetworkCredential(socks5.Username, socks5.Password);

        using var handler = new HttpClientHandler { Proxy = proxy, UseProxy = true };
        using var client = new HttpClient(handler) { Timeout = PerSourceTimeout };
        client.DefaultRequestHeaders.UserAgent.ParseAdd("curl/8.0");
        client.DefaultRequestHeaders.Accept.ParseAdd("application/json");

        foreach (var url in Sources)
        {
            ct.ThrowIfCancellationRequested();
            try
            {
                using var response = await client.GetAsync(url, ct).ConfigureAwait(false);
                if (!response.IsSuccessStatusCode)
                    continue;

                using var doc = JsonDocument.Parse(await response.Content.ReadAsStringAsync(ct).ConfigureAwait(false));
                if (Parse(doc.RootElement) is { } info)
                    return info;
            }
            catch (Exception e) when (e is not OperationCanceledException || !ct.IsCancellationRequested)
            {
                Log.Debug(e, "IP info from {Url} failed", url);
            }
        }

        return null;
    }

    /// <summary>
    ///     Reads <c>ip</c> and a country code from any of the providers' shapes: <c>country_code</c>,
    ///     <c>country_iso</c>, or <c>country</c> when it is a two-letter code. Needs both, else <c>null</c>.
    /// </summary>
    public static IpInfo? Parse(JsonElement json)
    {
        if (json.ValueKind != JsonValueKind.Object)
            return null;

        // ipwho.is reports failures as 200 with "success": false.
        if (json.TryGetProperty("success", out var success) && success.ValueKind == JsonValueKind.False)
            return null;

        var ip = GetString(json, "ip");
        var country = GetString(json, "country_code") ?? GetString(json, "country_iso");
        if (country == null && GetString(json, "country") is { Length: 2 } c)
            country = c;

        if (ip == null || country == null || country.Length != 2)
            return null;

        return new IpInfo(ip, country.ToUpperInvariant());
    }

    private static string? GetString(JsonElement json, string name)
    {
        return json.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.String && value.GetString() is { } text &&
               !string.IsNullOrWhiteSpace(text)
            ? text.Trim()
            : null;
    }
}
