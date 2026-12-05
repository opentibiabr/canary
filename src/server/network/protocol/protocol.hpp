/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "server/server_definitions.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <functional>
	#include <span>
	#include <string_view>
	#include <zlib.h>
#endif

class OutputMessage;
using OutputMessage_ptr = std::shared_ptr<OutputMessage>;
class Connection;
using Connection_ptr = std::shared_ptr<Connection>;
using ConnectionWeak_ptr = std::weak_ptr<Connection>;

class NetworkMessage;

class Protocol : public std::enable_shared_from_this<Protocol> {
public:
	explicit Protocol(const Connection_ptr &initConnection);

	virtual ~Protocol() = default;

	// non-copyable
	Protocol(const Protocol &) = delete;
	Protocol &operator=(const Protocol &) = delete;

	virtual void parsePacket(NetworkMessage &) { }

	virtual void onSendMessage(const OutputMessage_ptr &msg);
	bool onRecvMessage(NetworkMessage &msg);
	bool sendRecvMessageCallback(NetworkMessage &msg);
	virtual void onRecvFirstMessage(NetworkMessage &msg) = 0;
	virtual void onConnectionAccepted();
	virtual void sendLoginChallenge() { }

	bool isConnectionExpired() const;

	Connection_ptr getConnection() const;

	uint32_t getIP() const;

	// Use this function for autosend messages only
	OutputMessage_ptr getOutputBuffer(int32_t size);

	OutputMessage_ptr &getCurrentBuffer() {
		return outputBuffer;
	}

	void send(OutputMessage_ptr msg) const;

	/**
	 * Replaces an unencoded payload with its raw-deflate encoding.
	 *
	 * The payload is replaced only when deflate finishes inside @p scratch and the result is strictly
	 * smaller than the input, so compression can never grow a frame past MAX_PROTOCOL_BODY_LENGTH or
	 * send truncated data. The stream is reset on every path so a failed frame cannot affect the next one.
	 *
	 * @return true when @p msg now holds compressed data; false leaves @p msg unchanged.
	 */
	static bool compressPayload(z_stream &stream, std::span<char> scratch, OutputMessage &msg);

protected:
	void disconnect() const;
	bool dispatchProtocolTask(std::function<void()> &&task, std::string_view context, uint32_t expiresAfterMs = 0) const;
	uint64_t scheduleProtocolTask(uint32_t delay, std::function<void()> &&task, std::string_view context) const;

	void enableXTEAEncryption() {
		encryptionEnabled = true;
	}
	void setXTEAKey(const uint32_t* newKey) {
		if (std::memcpy(key.data(), newKey, sizeof(uint32_t) * key.size()) == nullptr) {
			g_logger().error("[{}] memcpy failed while setting XTEA key", __FUNCTION__);
			return;
		}
	}

	void setChecksumMethod(ChecksumMethods_t method) {
		checksumMethod = method;
	}

	static bool RSA_decrypt(NetworkMessage &msg);

	void setRawMessages(bool value) {
		rawMessages = value;
	}

	virtual void release() { }

private:
	struct ZStream {
		ZStream() noexcept;

		~ZStream() {
			if (stream) {
				deflateEnd(stream.get());
			}
		}

		std::unique_ptr<z_stream> stream;
		std::array<char, NETWORKMESSAGE_MAXSIZE> buffer {};
	};

	void XTEA_transform(uint8_t* buffer, size_t messageLength, bool encrypt) const;
	void XTEA_encrypt(OutputMessage &msg) const;
	bool XTEA_decrypt(NetworkMessage &msg) const;
	bool compression(OutputMessage &msg) const;

	OutputMessage_ptr outputBuffer;

	const ConnectionWeak_ptr connectionPtr;
	std::array<uint32_t, 4> key = {};
	uint32_t serverSequenceNumber = 0;
	uint32_t clientSequenceNumber = 0;
	std::underlying_type_t<ChecksumMethods_t> checksumMethod = CHECKSUM_METHOD_NONE;
	bool encryptionEnabled = false;
	bool rawMessages = false;

	friend class Connection;
	friend class TransportCodec;
};
