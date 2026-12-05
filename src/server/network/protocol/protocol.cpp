/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "server/network/protocol/protocol.hpp"

#include "config/configmanager.hpp"
#include "server/network/connection/connection.hpp"
#include "server/network/message/outputmessage.hpp"
#include "server/network/protocol/transport_codec.hpp"
#include "security/rsa.hpp"
#include "game/scheduling/dispatcher.hpp"
#include "utils/tools.hpp"

Protocol::Protocol(const Connection_ptr &initConnection) :
	connectionPtr(initConnection) {
	if (initConnection) {
		initConnection->setTransportCodec(TransportCodecs::currentModern());
	}
}

void Protocol::onSendMessage(const OutputMessage_ptr &msg) {
	if (!rawMessages) {
		if (const auto &connection = getConnection()) {
			connection->getTransportCodec().encodeOutbound(*this, *msg);
		}
	}
}

bool Protocol::sendRecvMessageCallback(NetworkMessage &msg) {
	return dispatchProtocolTask(
		[&msg, protocolWeak = std::weak_ptr<Protocol>(shared_from_this())]() {
			if (const auto &protocol = protocolWeak.lock()) {
				if (const auto &protocolConnection = protocol->getConnection()) {
					protocol->parsePacket(msg);
					protocolConnection->resumeWork();
				}
			}
		},
		__FUNCTION__
	);
}

bool Protocol::onRecvMessage(NetworkMessage &msg) {
	const auto &connection = getConnection();
	if (!connection || !connection->getTransportCodec().prepareInbound(*this, msg)) {
		return false;
	}

	return sendRecvMessageCallback(msg);
}

void Protocol::onConnectionAccepted() {
	sendLoginChallenge();
}

OutputMessage_ptr Protocol::getOutputBuffer(int32_t size) {
	// dispatcher thread
	if (!outputBuffer) {
		outputBuffer = OutputMessagePool::getOutputMessage();
	} else if ((outputBuffer->getLength() + size) > MAX_PROTOCOL_BODY_LENGTH) {
		send(outputBuffer);
		outputBuffer = OutputMessagePool::getOutputMessage();
	}
	// Direct sends (login challenge, disconnect, status) stay on their own queue slots.
	outputBuffer->allowQueueCoalesce();
	return outputBuffer;
}

void Protocol::send(OutputMessage_ptr msg) const {
	if (auto connection = getConnection()) {
		connection->send(msg);
	}
}

bool Protocol::dispatchProtocolTask(std::function<void()> &&task, std::string_view context, uint32_t expiresAfterMs) const {
	const bool accepted = g_dispatcher().addProtocolEvent(std::move(task), context, reinterpret_cast<uintptr_t>(this), expiresAfterMs);
	if (!accepted) {
		if (const auto &connection = getConnection()) {
			connection->close(FORCE_CLOSE);
		}
	}
	return accepted;
}

uint64_t Protocol::scheduleProtocolTask(uint32_t delay, std::function<void()> &&task, std::string_view context) const {
	const auto eventId = g_dispatcher().scheduleEvent(delay, std::move(task), context, DispatcherLane::ProtocolInput, reinterpret_cast<uintptr_t>(this));
	if (eventId == 0) {
		if (const auto &connection = getConnection()) {
			connection->close(FORCE_CLOSE);
		}
	}
	return eventId;
}

void Protocol::disconnect() const {
	if (const auto connection = getConnection()) {
		connection->close();
	}
}

void Protocol::XTEA_transform(uint8_t* buffer, size_t messageLength, bool encrypt) const {
	constexpr uint32_t delta = 0x61C88647;
	size_t readPos = 0;
	const std::array<uint32_t, 4> newKey = key;

	std::array<std::array<uint32_t, 2>, 32> precachedControlSum;
	uint32_t sum = encrypt ? 0 : 0xC6EF3720;

	// Precompute control sums
	if (encrypt) {
		for (size_t i = 0; i < 32; ++i) {
			precachedControlSum[i][0] = sum + newKey[sum & 3];
			sum -= delta;
			precachedControlSum[i][1] = sum + newKey[(sum >> 11) & 3];
		}
	} else {
		for (size_t i = 0; i < 32; ++i) {
			precachedControlSum[i][0] = sum + newKey[(sum >> 11) & 3];
			sum += delta;
			precachedControlSum[i][1] = sum + newKey[sum & 3];
		}
	}

	// A short final block would read past the message and, near the end of the
	// allocation, past the buffer. Callers pad to a multiple of 8 before encrypting.
	if ((messageLength % 8) != 0) {
		g_logger().error("[{}] refusing to transform {} bytes that are not a multiple of 8", __FUNCTION__, messageLength);
		return;
	}

	while (readPos + 8 <= messageLength) {
		std::array<uint8_t, 8> tempBuffer;
		if (std::memcpy(tempBuffer.data(), buffer + readPos, tempBuffer.size()) == nullptr) {
			g_logger().error("[{}] memcpy failed while preparing XTEA block", __FUNCTION__);
			return;
		}

		// Convert bytes to uint32_t considering little-endian order
		std::array<uint8_t, 4> bytes0;
		std::array<uint8_t, 4> bytes1;
		std::copy_n(tempBuffer.begin(), 4, bytes0.begin());
		std::copy_n(tempBuffer.begin() + 4, 4, bytes1.begin());

		uint32_t vData0 = std::bit_cast<uint32_t>(bytes0);
		uint32_t vData1 = std::bit_cast<uint32_t>(bytes1);

		if (encrypt) {
			for (size_t i = 0; i < 32; ++i) {
				vData0 += ((vData1 << 4 ^ vData1 >> 5) + vData1) ^ precachedControlSum[i][0];
				vData1 += ((vData0 << 4 ^ vData0 >> 5) + vData0) ^ precachedControlSum[i][1];
			}
		} else {
			for (size_t i = 0; i < 32; ++i) {
				vData1 -= ((vData0 << 4 ^ vData0 >> 5) + vData0) ^ precachedControlSum[i][0];
				vData0 -= ((vData1 << 4 ^ vData1 >> 5) + vData1) ^ precachedControlSum[i][1];
			}
		}

		// Convert vData back to bytes
		bytes0 = std::bit_cast<std::array<uint8_t, 4>>(vData0);
		bytes1 = std::bit_cast<std::array<uint8_t, 4>>(vData1);

		// Copy transformed bytes back to buffer
		std::copy_n(bytes0.begin(), 4, buffer + readPos);
		std::copy_n(bytes1.begin(), 4, buffer + readPos + 4);

		readPos += 8;
	}
}

void Protocol::XTEA_encrypt(OutputMessage &outputMessage) const {
	// Ensure the message length is a multiple of 8
	size_t paddingBytes = outputMessage.getLength() % 8;
	if (paddingBytes != 0) {
		outputMessage.addPaddingBytes(8 - paddingBytes);
	}

	uint8_t* buffer = outputMessage.getOutputBuffer();
	size_t messageLength = outputMessage.getLength();

	XTEA_transform(buffer, messageLength, true);
}

bool Protocol::XTEA_decrypt(NetworkMessage &msg) const {
	uint16_t msgLength = msg.getLength() - (checksumMethod == CHECKSUM_METHOD_NONE ? 2 : 6);
	uint8_t* buffer = msg.getBuffer() + msg.getBufferPosition();
	if ((msgLength % 8) != 0) {
		g_logger().error("XTEA_decrypt Failed - invalid block size: {}", msgLength);
		for (int i = 0; i < msgLength; ++i) {
			fmt::print("{:02X} ", buffer[i]);
		}
		fmt::print("\n");
		return false;
	}

	size_t messageLength = msgLength;

	XTEA_transform(buffer, messageLength, false);

	const uint8_t paddingSize = msg.getByte();
	if (messageLength <= static_cast<size_t>(paddingSize) + sizeof(uint8_t)) {
		g_logger().error("XTEA_decrypt Failed - invalid padding size: {} for {} decrypted bytes", paddingSize, messageLength);
		return false;
	}

	const auto payloadLength = messageLength - paddingSize - sizeof(uint8_t);
	msg.setLength(static_cast<NetworkMessage::MsgSize_t>(messageLength - paddingSize));
	msg.setPayloadLength(static_cast<NetworkMessage::MsgSize_t>(payloadLength));
	return true;
}

bool Protocol::RSA_decrypt(NetworkMessage &msg) {
	if ((msg.getLength() - msg.getBufferPosition()) < 128) {
		return false;
	}

	const auto charData = static_cast<char*>(static_cast<void*>(msg.getBuffer()));
	// Does not break strict aliasing
	g_RSA().decrypt(charData + msg.getBufferPosition());
	return (msg.getByte() == 0);
}

bool Protocol::isConnectionExpired() const {
	return connectionPtr.expired();
}

Connection_ptr Protocol::getConnection() const {
	return connectionPtr.lock();
}

uint32_t Protocol::getIP() const {
	if (const auto protocolConnection = getConnection()) {
		return protocolConnection->getIP();
	}

	return 0;
}

bool Protocol::compression(OutputMessage &outputMessage) const {
	if (checksumMethod != CHECKSUM_METHOD_SEQUENCE) {
		return false;
	}

	static thread_local auto compress_ptr = std::make_unique<ZStream>();
	static const auto &compress = compress_ptr;

	if (!compress->stream) {
		return false;
	}

	const auto outputMessageSize = outputMessage.getLength();
	if (outputMessageSize > NETWORKMESSAGE_MAXSIZE) {
		g_logger().error("[NetworkMessage::compression] - Exceded NetworkMessage max size: {}, actually size: {}", NETWORKMESSAGE_MAXSIZE, outputMessageSize);
		return false;
	}

	compress->stream->next_in = outputMessage.getOutputBuffer();
	compress->stream->avail_in = outputMessageSize;
	compress->stream->next_out = reinterpret_cast<Bytef*>(compress->buffer.data());
	compress->stream->avail_out = NETWORKMESSAGE_MAXSIZE;

	const int32_t ret = deflate(compress->stream.get(), Z_FINISH);
	const auto totalSize = static_cast<size_t>(compress->stream->total_out);
	// The stream is thread-local and reused. Reset it on every attempt so a
	// buffer that could not finish does not poison the next packet.
	deflateReset(compress->stream.get());

	// Z_OK means the output buffer filled before the stream finished. Keep the
	// original body instead of framing a truncated, or empty, compressed packet.
	if (ret != Z_STREAM_END || totalSize == 0 || totalSize > static_cast<size_t>(MAX_PROTOCOL_BODY_LENGTH)) {
		return false;
	}
	if (totalSize + static_cast<size_t>(NetworkMessage::INITIAL_BUFFER_POSITION) >= static_cast<size_t>(MAX_BODY_LENGTH)) {
		return false;
	}

	outputMessage.reset();
	outputMessage.addBytes(compress->buffer.data(), totalSize);
	return outputMessage.getLength() == totalSize;
}

Protocol::ZStream::ZStream() noexcept {
	const int32_t compressionLevel = g_configManager().getNumber(COMPRESSION_LEVEL);
	if (compressionLevel <= 0) {
		return;
	}

	stream = std::make_unique<z_stream>();
	stream->zalloc = nullptr;
	stream->zfree = nullptr;
	stream->opaque = nullptr;

	if (deflateInit2(stream.get(), compressionLevel, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY) != Z_OK) {
		stream.reset();
		g_logger().error("[Protocol::enableCompression()] - Zlib deflateInit2 error: {}", (stream->msg ? stream->msg : " unknown error"));
	}
}
