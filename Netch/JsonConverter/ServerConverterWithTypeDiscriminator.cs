using System.Text.Json;
using System.Text.Json.Serialization;
using Netch.Enums;
using Netch.Models;
using Netch.Utils;

namespace Netch.JsonConverter;

public class ServerConverterWithTypeDiscriminator : JsonConverter<Server>
{
    public override Server Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options)
    {
        var jsonElement = JsonSerializer.Deserialize<JsonElement>(ref reader);
        if (!jsonElement.TryGetProperty("ConfigType", out var configType) &&
            !jsonElement.TryGetProperty("Type", out configType))
        {
            throw new JsonException("Server ConfigType is missing or invalid.");
        }

        var typeName = configType.ValueKind switch
        {
            JsonValueKind.String => configType.GetString(),
            JsonValueKind.Number when configType.TryGetInt32(out var value) => Enum.GetName(typeof(EConfigType), value),
            _ => null
        };
        if (typeName.IsNullOrWhiteSpace())
            throw new JsonException("Server ConfigType is missing or invalid.");

        var type = ServerHelper.GetTypeByTypeName(typeName);
        var server = (Server)jsonElement.Deserialize(type)!;

        // Migrate legacy Netch 1.x server fields if present
        if (string.IsNullOrEmpty(server.Address) && jsonElement.TryGetProperty("Hostname", out var hostProp) && hostProp.ValueKind == JsonValueKind.String)
            server.Address = hostProp.GetString() ?? string.Empty;
        if (string.IsNullOrEmpty(server.Remarks) && jsonElement.TryGetProperty("Remark", out var remarkProp) && remarkProp.ValueKind == JsonValueKind.String)
            server.Remarks = remarkProp.GetString() ?? string.Empty;
        if (string.IsNullOrEmpty(server.Password) && jsonElement.TryGetProperty("UserID", out var uidProp) && uidProp.ValueKind == JsonValueKind.String)
            server.Password = uidProp.GetString() ?? string.Empty;
        if (string.IsNullOrEmpty(server.Network) && jsonElement.TryGetProperty("TransferProtocol", out var netProp) && netProp.ValueKind == JsonValueKind.String)
            server.Network = netProp.GetString() ?? string.Empty;
        if (string.IsNullOrEmpty(server.ProtoExtra.Flow) && jsonElement.TryGetProperty("Flow", out var flowProp) && flowProp.ValueKind == JsonValueKind.String)
            server.ProtoExtra.Flow = flowProp.GetString();

        return server;
    }

    public override void Write(Utf8JsonWriter writer, Server value, JsonSerializerOptions options)
    {
        JsonSerializer.Serialize<object>(writer, value, options);
    }
}
