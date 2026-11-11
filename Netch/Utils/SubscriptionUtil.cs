using Netch.Models;

namespace Netch.Utils;

public static class SubscriptionUtil
{
    /// <summary>Updates every enabled subscription.</summary>
    public static Task UpdateServersAsync(string? proxyServer = default)
    {
        return UpdateServersAsync(Global.Settings.Subscription.Where(item => item.Enable).ToList(), proxyServer, notify: true);
    }

    /// <summary>
    ///     Downloads and parses the given subscriptions in parallel on the thread pool, then replaces their
    ///     server groups back on the caller's context (the UI thread), so the server list and subscription
    ///     metadata are never mutated while the UI, the delay tester or a save is reading them.
    ///     Returns how many succeeded.
    /// </summary>
    [Fody.ConfigureAwait(true)]
    public static async Task<int> UpdateServersAsync(IReadOnlyCollection<Subscription> items, string? proxyServer, bool notify)
    {
        var results = await Task.WhenAll(items.Select(item => Task.Run(() => FetchAsync(item, proxyServer, notify))));

        var succeeded = 0;
        foreach (var (item, servers, headers) in results)
        {
            if (servers == null || headers == null)
                continue;

            Global.Settings.Server.RemoveAll(server => server.Group.Equals(item.Remark));
            Global.Settings.Server.AddRange(servers);
            ApplyMetadata(item, headers);
            succeeded++;

            if (notify)
                Global.MainForm.NotifyTip(i18N.TranslateFormat("Update {1} server(s) from {0}", item.Remark, servers.Count));
        }

        return succeeded;
    }

    private static async Task<(Subscription Item, List<Server>? Servers, Dictionary<string, string>? Headers)> FetchAsync(Subscription item,
        string? proxyServer,
        bool notify)
    {
        try
        {
            var (content, headers) = await WebUtil.DownloadSubscriptionAsync(item.Link, item.UserAgent, proxyServer).ConfigureAwait(false);

            var text = SubscriptionParser.SafeDecodeBase64(content.Trim());
            var mergedHeaders = SubscriptionParser.MergeHeaders(headers, SubscriptionParser.ParseHeadersFromContent(text));

            text = await SubscriptionParser.ExpandLinksAsync(text,
                    async (url, ct) => (await WebUtil.DownloadSubscriptionAsync(url, item.UserAgent, proxyServer, ct).ConfigureAwait(false)).Content)
                .ConfigureAwait(false);

            var servers = ShareLink.ParseText(text);

            // An empty result is almost always a panel error page, an expired token or a blocked request.
            // Keep the nodes the user already has instead of wiping the group.
            if (servers.Count == 0)
                throw new InvalidDataException(i18N.Translate("Subscription returned no usable server, existing servers kept"));

            foreach (var server in servers)
                server.Group = item.Remark;

            return (item, servers, mergedHeaders);
        }
        catch (Exception e)
        {
            if (notify)
                Global.MainForm.NotifyTip($"{i18N.TranslateFormat("Update servers failed from {0}", item.Remark)}\n{e.Message}", info: false);

            // The link carries the user's token: log the remark, not the URL.
            Log.Warning(e, "Update servers failed from subscription {Remark}", item.Remark);
            return (item, null, null);
        }
    }

    internal static void ApplyMetadata(Subscription item, IReadOnlyDictionary<string, string> headers)
    {
        item.LastUpdate = DateTimeOffset.UtcNow.ToUnixTimeSeconds();
        item.ProviderUpdateInterval = SubscriptionParser.ParseUpdateIntervalHours(headers);

        var title = SubscriptionParser.ParseTitle(headers);
        item.Title = string.IsNullOrWhiteSpace(title) ? null : title;

        if (headers.TryGetValue("subscription-userinfo", out var userInfo) && SubscriptionParser.ParseSubscriptionInfo(userInfo) is { } info)
        {
            item.Upload = info.Upload;
            item.Download = info.Download;
            item.Total = info.Total;
            item.Expire = info.Expire?.ToUnixTimeSeconds();
        }
        else
        {
            item.Upload = item.Download = item.Total = item.Expire = null;
        }
    }
}
