// <copyright file="VoiceCodec.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.Client.Library;

using System;
using System.Collections.Concurrent;
using System.Runtime.InteropServices;
using System.Threading;
using Concentus;
using Concentus.Enums;

/// <summary>
/// The Opus encoders and decoders of the voice chat, for the native client: it records and plays the audio, this
/// encodes and decodes it. Concentus is a port of Opus to C#, so the client needs no native Opus library.
/// </summary>
/// <remarks>
/// Each encoder and decoder is used by one thread at a time, the client's main loop.
/// </remarks>
public static unsafe class VoiceCodec
{
    /// <summary>
    /// The sample rate of the voice chat: wide band, which is clear for voices and small on the wire.
    /// </summary>
    private const int SampleRate = 16000;

    /// <summary>
    /// The voice chat is mono.
    /// </summary>
    private const int Channels = 1;

    /// <summary>
    /// The bit rate of the encoder: clear speech at about 3 kB per second.
    /// </summary>
    private const int Bitrate = 24000;

    /// <summary>
    /// The expected packet loss in percent, so that the encoder adds what the decoder needs to hide a lost frame.
    /// Over TCP nothing is lost, but late frames are dropped by the client.
    /// </summary>
    private const int ExpectedPacketLossPercent = 5;

    private static readonly ConcurrentDictionary<int, IOpusEncoder> Encoders = new();

    private static readonly ConcurrentDictionary<int, IOpusDecoder> Decoders = new();

    private static int _lastHandle;

    /// <summary>
    /// Creates an encoder for 16 kHz mono.
    /// </summary>
    /// <returns>The handle of the encoder; 0, if it couldn't be created.</returns>
    [UnmanagedCallersOnly(EntryPoint = "VoiceEncoder_Create")]
    public static int CreateEncoder()
    {
        try
        {
            OpusCodecFactory.AttemptToUseNativeLibrary = false;
            var encoder = OpusCodecFactory.CreateEncoder(SampleRate, Channels, OpusApplication.OPUS_APPLICATION_VOIP);
            encoder.Bitrate = Bitrate;
            encoder.SignalType = OpusSignal.OPUS_SIGNAL_VOICE;
            encoder.UseInbandFEC = true;
            encoder.PacketLossPercent = ExpectedPacketLossPercent;
            var handle = Interlocked.Increment(ref _lastHandle);
            Encoders[handle] = encoder;
            return handle;
        }
        catch (Exception ex)
        {
            ManagedLog.Write(ManagedLog.Level.Error, $"VOICE: Encoder creation failed: {ex}");
            return 0;
        }
    }

    /// <summary>
    /// Encodes one frame of audio.
    /// </summary>
    /// <param name="handle">The handle of the encoder.</param>
    /// <param name="pcm">The samples of the frame: 16 bit, 2.5 to 60 ms (e.g. 320 samples for 20 ms).</param>
    /// <param name="sampleCount">The number of samples.</param>
    /// <param name="output">The buffer for the encoded frame.</param>
    /// <param name="capacity">The size of <paramref name="output"/>.</param>
    /// <returns>The number of bytes of the encoded frame; a negative value, if it failed.</returns>
    [UnmanagedCallersOnly(EntryPoint = "VoiceEncoder_Encode")]
    public static int Encode(int handle, short* pcm, int sampleCount, byte* output, int capacity)
    {
        if (pcm == null || output == null || sampleCount <= 0 || capacity <= 0
            || !Encoders.TryGetValue(handle, out var encoder))
        {
            return -1;
        }

        try
        {
            return encoder.Encode(new ReadOnlySpan<short>(pcm, sampleCount), sampleCount, new Span<byte>(output, capacity), capacity);
        }
        catch (Exception ex)
        {
            ManagedLog.Write(ManagedLog.Level.Error, $"VOICE: Encoding failed: {ex.Message}");
            return -1;
        }
    }

    /// <summary>
    /// Destroys an encoder.
    /// </summary>
    /// <param name="handle">The handle of the encoder.</param>
    [UnmanagedCallersOnly(EntryPoint = "VoiceEncoder_Destroy")]
    public static void DestroyEncoder(int handle)
    {
        if (Encoders.TryRemove(handle, out var encoder))
        {
            encoder.Dispose();
        }
    }

    /// <summary>
    /// Creates a decoder for 16 kHz mono, one per speaker: a decoder keeps the state of its stream.
    /// </summary>
    /// <returns>The handle of the decoder; 0, if it couldn't be created.</returns>
    [UnmanagedCallersOnly(EntryPoint = "VoiceDecoder_Create")]
    public static int CreateDecoder()
    {
        try
        {
            OpusCodecFactory.AttemptToUseNativeLibrary = false;
            var decoder = OpusCodecFactory.CreateDecoder(SampleRate, Channels);
            var handle = Interlocked.Increment(ref _lastHandle);
            Decoders[handle] = decoder;
            return handle;
        }
        catch (Exception ex)
        {
            ManagedLog.Write(ManagedLog.Level.Error, $"VOICE: Decoder creation failed: {ex}");
            return 0;
        }
    }

    /// <summary>
    /// Decodes one frame; without data, it makes up the frame which was lost, from what came before.
    /// </summary>
    /// <param name="handle">The handle of the decoder.</param>
    /// <param name="data">The encoded frame; null for a lost frame.</param>
    /// <param name="length">The number of bytes of <paramref name="data"/>; 0 for a lost frame.</param>
    /// <param name="pcm">The buffer for the samples.</param>
    /// <param name="sampleCapacity">The number of samples the buffer holds; for a lost frame, the length of the frame.</param>
    /// <returns>The number of decoded samples; a negative value, if it failed.</returns>
    [UnmanagedCallersOnly(EntryPoint = "VoiceDecoder_Decode")]
    public static int Decode(int handle, byte* data, int length, short* pcm, int sampleCapacity)
    {
        if (pcm == null || sampleCapacity <= 0 || length < 0 || (length > 0 && data == null)
            || !Decoders.TryGetValue(handle, out var decoder))
        {
            return -1;
        }

        try
        {
            var input = length > 0 ? new ReadOnlySpan<byte>(data, length) : ReadOnlySpan<byte>.Empty;
            return decoder.Decode(input, new Span<short>(pcm, sampleCapacity), sampleCapacity, false);
        }
        catch (Exception ex)
        {
            ManagedLog.Write(ManagedLog.Level.Error, $"VOICE: Decoding failed: {ex.Message}");
            return -1;
        }
    }

    /// <summary>
    /// Destroys a decoder.
    /// </summary>
    /// <param name="handle">The handle of the decoder.</param>
    [UnmanagedCallersOnly(EntryPoint = "VoiceDecoder_Destroy")]
    public static void DestroyDecoder(int handle)
    {
        if (Decoders.TryRemove(handle, out var decoder))
        {
            decoder.Dispose();
        }
    }
}
