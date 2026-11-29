using System.Collections.Concurrent;

namespace TtsPersonaLab.Services;

/// <summary>In-memory store for synthesized audio so the <c>&lt;audio&gt;</c> tag can
/// pull it back over HTTP at <c>/api/audio/&lt;id&gt;</c>.</summary>
public sealed class AudioCache
{
    private readonly ConcurrentDictionary<string, CachedAudio> _items = new();

    public string Add(byte[] data, string contentType)
    {
        var id = Guid.NewGuid().ToString("N")[..16];
        _items[id] = new CachedAudio(data, contentType);
        return id;
    }

    public bool TryGet(string id, out CachedAudio? audio) => _items.TryGetValue(id, out audio);
}

public sealed record CachedAudio(byte[] Data, string ContentType);
