using System.Text.Json.Serialization;

namespace Netch.Models;

public class Subscription
{
    /// <summary>
    ///     启用状态
    /// </summary>
    public bool Enable { get; set; } = true;

    /// <summary>
    ///     链接
    /// </summary>
    public string Link { get; set; } = string.Empty;

    /// <summary>
    ///     备注
    /// </summary>
    public string Remark { get; set; } = string.Empty;

    /// <summary>
    ///     User Agent
    /// </summary>
    public string UserAgent { get; set; } = string.Empty;

    /// <summary>
    ///     自动更新间隔（小时）。0 表示使用订阅返回的 profile-update-interval，-1 表示禁用自动更新
    /// </summary>
    public int UpdateInterval { get; set; }

    /// <summary>
    ///     订阅返回的 profile-update-interval（小时），由更新时写入
    /// </summary>
    public int? ProviderUpdateInterval { get; set; }

    /// <summary>
    ///     订阅返回的标题（profile-title / content-disposition），仅用于显示
    /// </summary>
    public string? Title { get; set; }

    /// <summary>
    ///     已用上传流量（字节）
    /// </summary>
    public long? Upload { get; set; }

    /// <summary>
    ///     已用下载流量（字节）
    /// </summary>
    public long? Download { get; set; }

    /// <summary>
    ///     总流量（字节），null 表示不限
    /// </summary>
    public long? Total { get; set; }

    /// <summary>
    ///     到期时间（Unix 秒），null 表示不过期
    /// </summary>
    public long? Expire { get; set; }

    /// <summary>
    ///     上次成功更新时间（Unix 秒）
    /// </summary>
    public long? LastUpdate { get; set; }

    /// <summary>
    ///     实际生效的自动更新间隔；null 表示不自动更新
    /// </summary>
    [JsonIgnore]
    public TimeSpan? EffectiveUpdateInterval => UpdateInterval switch
    {
        > 0 => TimeSpan.FromHours(UpdateInterval),
        0 when ProviderUpdateInterval is > 0 => TimeSpan.FromHours(ProviderUpdateInterval.Value),
        _ => null
    };

    public bool IsAutoUpdateDue(DateTimeOffset now)
    {
        if (!Enable || EffectiveUpdateInterval is not { } interval)
            return false;

        return LastUpdate is not { } last || now - DateTimeOffset.FromUnixTimeSeconds(last) >= interval;
    }
}