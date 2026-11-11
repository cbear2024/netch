using System.Text;
using System.Text.RegularExpressions;

namespace Netch.Utils;

/// <summary>
///     Traffic and expiry reported by a subscription's <c>subscription-userinfo</c> header.
/// </summary>
/// <param name="Upload">Bytes uploaded.</param>
/// <param name="Download">Bytes downloaded.</param>
/// <param name="Total">Traffic quota in bytes; <c>null</c> means unlimited.</param>
/// <param name="Expire">Expiry time (UTC); <c>null</c> means it never expires.</param>
public sealed record SubscriptionInfo(long Upload, long Download, long? Total, DateTimeOffset? Expire)
{
    public long Used => Upload + Download;
}

/// <summary>
///     Format-level parsing of subscription responses, ported from Hiddify's <c>ProfileParser</c>.
///     Pure functions only, so they can be unit tested without network or settings.
/// </summary>
public static class SubscriptionParser
{
    /// <summary>Expiry timestamps beyond this (seconds) mean "never" (same cut-off as Hiddify).</summary>
    public const long InfiniteTimeThreshold = 92_233_720_368;

    /// <summary>Headers we accept from the HTTP response or from <c>#key: value</c> lines in the body.</summary>
    public static readonly string[] AllowedHeaders =
    {
        "profile-title",
        "content-disposition",
        "subscription-userinfo",
        "profile-update-interval",
        "support-url",
        "profile-web-page-url"
    };

    private static readonly UTF8Encoding StrictUtf8 = new(false, true);

    /// <summary>
    ///     Decodes a (URL-safe or standard) Base64 subscription body. Whitespace and line breaks inside the
    ///     Base64 text are ignored and missing padding is tolerated. Returns the input unchanged when it is
    ///     not Base64 or does not decode to valid UTF-8, so plain-text link lists pass straight through.
    /// </summary>
    public static string SafeDecodeBase64(string text)
    {
        if (string.IsNullOrWhiteSpace(text))
            return text;

        var trimmed = text.Trim();

        // A plain link list is never Base64: "://" contains characters outside the Base64 alphabet.
        if (trimmed.Contains("://", StringComparison.Ordinal))
            return text;

        var sb = new StringBuilder(trimmed.Length + 3);
        foreach (var c in trimmed)
        {
            if (char.IsWhiteSpace(c))
                continue;

            sb.Append(c switch { '-' => '+', '_' => '/', _ => c });
        }

        // Some servers pad, some do not, some pad wrongly: strip and re-pad.
        var body = sb.ToString().TrimEnd('=');
        if (body.Length % 4 == 1)
            return text;

        body = body.PadRight(body.Length + (4 - body.Length % 4) % 4, '=');

        try
        {
            return StrictUtf8.GetString(Convert.FromBase64String(body));
        }
        catch (FormatException)
        {
            return text;
        }
        catch (DecoderFallbackException)
        {
            return text;
        }
    }

    /// <summary>
    ///     Reads <c>#key: value</c> or <c>//key: value</c> lines from the first 10 lines of the body, which some
    ///     panels use to deliver subscription headers in-band.
    /// </summary>
    public static Dictionary<string, string> ParseHeadersFromContent(string decodedContent)
    {
        var headers = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var lines = decodedContent.Split('\n');
        for (var i = 0; i < Math.Min(lines.Length, 10); i++)
        {
            var line = lines[i].Trim();
            string rest;
            if (line.StartsWith('#'))
                rest = line[1..];
            else if (line.StartsWith("//", StringComparison.Ordinal))
                rest = line[2..];
            else
                continue;

            var index = rest.IndexOf(':');
            if (index <= 0)
                continue;

            headers[rest[..index].Trim().ToLowerInvariant()] = rest[(index + 1)..].Trim();
        }

        return headers;
    }

    /// <summary>
    ///     Merges response headers with in-body headers (response wins) and keeps only <see cref="AllowedHeaders" />
    ///     with non-empty values.
    /// </summary>
    public static Dictionary<string, string> MergeHeaders(IReadOnlyDictionary<string, string>? responseHeaders,
        IReadOnlyDictionary<string, string> contentHeaders)
    {
        var merged = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (var (key, value) in contentHeaders)
            merged[key] = value;

        if (responseHeaders != null)
            foreach (var (key, value) in responseHeaders)
                merged[key] = value;

        return merged.Where(p => AllowedHeaders.Contains(p.Key, StringComparer.OrdinalIgnoreCase) && !string.IsNullOrWhiteSpace(p.Value))
            .ToDictionary(p => p.Key.ToLowerInvariant(), p => p.Value.Trim(), StringComparer.OrdinalIgnoreCase);
    }

    /// <summary>
    ///     Parses <c>upload=0; download=1024; total=10240; expire=1704054600</c>. Tolerates stray separators,
    ///     decimals and junk segments. <c>upload</c> and <c>download</c> are required; a missing, zero or unreadable
    ///     <c>total</c>/<c>expire</c> means unlimited / never.
    /// </summary>
    public static SubscriptionInfo? ParseSubscriptionInfo(string? value)
    {
        if (string.IsNullOrWhiteSpace(value))
            return null;

        var map = new Dictionary<string, long?>(StringComparer.OrdinalIgnoreCase);
        foreach (var segment in value.Split(';'))
        {
            var parts = segment.Split('=', 2);
            if (parts.Length < 2)
                continue;

            var key = parts[0].Trim();
            if (key.Length == 0)
                continue;

            map[key] = double.TryParse(parts[1].Trim(), System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var d) &&
                       double.IsFinite(d) && d >= 0 && d < long.MaxValue
                ? (long)d
                : null;
        }

        if (!map.TryGetValue("upload", out var upload) || upload == null || !map.TryGetValue("download", out var download) || download == null)
            return null;

        map.TryGetValue("total", out var total);
        map.TryGetValue("expire", out var expire);

        return new SubscriptionInfo(upload.Value,
            download.Value,
            total is null or 0 ? null : total,
            expire is null or 0 || expire > InfiniteTimeThreshold ? null : DateTimeOffset.FromUnixTimeSeconds(expire.Value));
    }

    /// <summary>
    ///     A title for the subscription from <c>profile-title</c> (plain or <c>base64:</c>) or the
    ///     <c>content-disposition</c> filename. Returns an empty string when neither yields one.
    /// </summary>
    public static string ParseTitle(IReadOnlyDictionary<string, string> headers)
    {
        if (headers.TryGetValue("profile-title", out var title))
        {
            var name = title.StartsWith("base64:", StringComparison.OrdinalIgnoreCase) ? DecodeBase64Title(title[7..]) : title.Trim();
            if (!string.IsNullOrWhiteSpace(name))
                return name;
        }

        if (headers.TryGetValue("content-disposition", out var disposition))
        {
            var name = FilenameFromContentDisposition(disposition);
            if (!string.IsNullOrWhiteSpace(name))
                return name;
        }

        return string.Empty;
    }

    public static string DecodeBase64Title(string value)
    {
        var input = value.Trim();
        var decoded = SafeDecodeBase64(input);
        return ReferenceEquals(decoded, input) ? string.Empty : decoded.Trim();
    }

    /// <summary>
    ///     Prefers RFC 5987 <c>filename*=UTF-8''%E4%B8%AD</c> (non-ASCII names) and falls back to <c>filename="x"</c>.
    /// </summary>
    public static string FilenameFromContentDisposition(string header)
    {
        var ext = Regex.Match(header, @"filename\*\s*=\s*(?:[^']*'[^']*')?([^;]+)", RegexOptions.IgnoreCase);
        if (ext.Success)
        {
            var raw = ext.Groups[1].Value.Trim().Trim('"');
            if (raw.Length > 0)
                try
                {
                    return Uri.UnescapeDataString(raw);
                }
                catch (UriFormatException)
                {
                    // fall back to the quoted form
                }
        }

        var plain = Regex.Match(header, "filename\\s*=\\s*\"([^\"]*)\"", RegexOptions.IgnoreCase);
        if (plain.Success)
            return plain.Groups[1].Value;

        var bare = Regex.Match(header, @"filename\s*=\s*([^;""]+)", RegexOptions.IgnoreCase);
        return bare.Success ? bare.Groups[1].Value.Trim() : string.Empty;
    }

    /// <summary><c>profile-update-interval</c>: a positive whole number of hours, anything else is ignored.</summary>
    public static int? ParseUpdateIntervalHours(IReadOnlyDictionary<string, string> headers)
    {
        return headers.TryGetValue("profile-update-interval", out var value) && int.TryParse(value.Trim(), out var hours) && hours > 0 ? hours : null;
    }

    /// <summary>
    ///     An http(s) line is a nested subscription link only when its URL has a path; HTTP proxy share links
    ///     (<c>http://user:pass@host:port</c>) have none.
    /// </summary>
    public static bool IsSubscriptionLink(string line)
    {
        line = line.Trim();
        if (!line.StartsWith("http://", StringComparison.OrdinalIgnoreCase) && !line.StartsWith("https://", StringComparison.OrdinalIgnoreCase))
            return false;

        if (!Uri.TryCreate(line, UriKind.Absolute, out var uri))
            return false;

        var path = uri.AbsolutePath;
        return path.Length > 0 && path != "/";
    }

    /// <summary>
    ///     Replaces each nested subscription link line with the (decoded) content it points to. At most four
    ///     downloads run at once; a link that fails is dropped and logged by host only (the URL carries a token).
    /// </summary>
    public static async Task<string> ExpandLinksAsync(string text, Func<string, CancellationToken, Task<string>> download,
        CancellationToken cancellationToken = default)
    {
        var lines = text.Split('\n');
        if (!lines.Any(IsSubscriptionLink))
            return text;

        var results = new string[lines.Length];
        using var gate = new SemaphoreSlim(4);
        await Task.WhenAll(lines.Select(async (line, i) =>
            {
                if (!IsSubscriptionLink(line))
                {
                    results[i] = line;
                    return;
                }

                await gate.WaitAsync(cancellationToken).ConfigureAwait(false);
                try
                {
                    results[i] = SafeDecodeBase64(await download(line.Trim(), cancellationToken).ConfigureAwait(false)).Trim();
                }
                catch (Exception e) when (e is not OperationCanceledException)
                {
                    Log.Warning("Dropped a nested subscription link that failed to download: {Host} ({Error})",
                        Uri.TryCreate(line.Trim(), UriKind.Absolute, out var u) ? u.Host : "<invalid>",
                        e.Message);

                    results[i] = string.Empty;
                }
                finally
                {
                    gate.Release();
                }
            }))
            .ConfigureAwait(false);

        return string.Join('\n', results);
    }

    /// <summary>Human readable byte size, e.g. <c>1.5 GB</c>.</summary>
    public static string FormatBytes(long bytes)
    {
        string[] units = { "B", "KB", "MB", "GB", "TB", "PB" };
        double value = bytes;
        var unit = 0;
        while (value >= 1024 && unit < units.Length - 1)
        {
            value /= 1024;
            unit++;
        }

        return unit == 0 ? $"{bytes} B" : $"{value:0.##} {units[unit]}";
    }
}
