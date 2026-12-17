// GL_timer.cpp
#include "GL_timer.h"

#if OPENGL_PROFILING

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <vector>

static OpenGLFrameTimer gFrameTimer;

void OpenGLFrameTimer::RollingAverage::Clear() {
	mSamples.clear();
	mSum = 0.0;
}

void OpenGLFrameTimer::RollingAverage::Push(double value) {
	mSamples.push_back(value);
	mSum += value;

	if (mSamples.size() > mCapacity) {
		mSum -= mSamples.front();
		mSamples.pop_front();
	}
}

double OpenGLFrameTimer::RollingAverage::GetValue() const {
	if (mSamples.empty()) return 0.0;
	return mSum / double(mSamples.size());
}

void OpenGLFrameTimer::TimestampQueries::EnsureAllocated() {
	if (mStart != 0) return;
	GLuint ids[2]{};
	glGenQueries(2, ids);
	mStart = ids[0];
	mEnd = ids[1];
}

void OpenGLFrameTimer::TimestampQueries::Delete() {
	if (mStart != 0) {
		const GLuint ids[] = { mStart, mEnd };
		glDeleteQueries(2, ids);
	}
	*this = {};
}

double OpenGLFrameTimer::TimestampQueries::ReadMilliseconds() const {
	GLuint64 start = 0;
	GLuint64 end = 0;
	glGetQueryObjectui64v(mStart, GL_QUERY_RESULT, &start);
	glGetQueryObjectui64v(mEnd, GL_QUERY_RESULT, &end);
	return double(end - start) / 1e6;
}

void OpenGLFrameTimer::Zone::DeleteQueries() {
	for (TimestampQueries& queries : mGpuQueries) {
		queries.Delete();
	}
}

std::string OpenGLFrameTimer::FormatMs(double ms, size_t precision) {
	std::ostringstream oss;
	oss.setf(std::ios::fixed);
	oss << std::setprecision((int)precision) << ms << " ms";
	return oss.str();
}

void OpenGLFrameTimer::ClearStrings() {
	m_zoneList.clear();
	m_cpuTimingList.clear();
	m_gpuTimingList.clear();
	m_totalCpuFrameTime.clear();
	m_totalGpuFrameTime.clear();
	m_totalGpuFrameTimeFloat = 0.0f;
}

void OpenGLFrameTimer::BuildStringsFromCurrentFrame() {
	ClearStrings();

	std::vector<const Zone*> ordered;
	ordered.reserve(mZones.size());

	for (const auto& kv : mZones) {
		const Zone& zone = kv.second;
		if (zone.mTouchedFrameId != mFrameId) continue;
		ordered.push_back(&zone);
	}

	std::sort(
		ordered.begin(),
		ordered.end(),
		[](const Zone* a, const Zone* b) {
			return a->mSubmissionOrder < b->mSubmissionOrder;
		}
	);

	// Color tags
	const std::string white =      "[COL=1.0,1.0,1.0,1.0]";
	const std::string orange =     "[COL=1.0,0.65,0.0,1.0]";
	const std::string yellow =     "[COL=1.0,1.0,0.0,1.0]";
	const std::string red =        "[COL=1.0,0.0,0.0,1.0]";
	const std::string lightBlue =  "[COL=0.68,0.85,0.9,1.0]";
	const std::string lightGreen = "[COL=0.56,0.93,0.56,1.0]";

	for (const Zone* zone : ordered) {
		// apply color tag if not white
		if (zone->mColor != ZoneColor::COL_WHITE) {
			std::string activeColor = white;

			switch (zone->mColor) {
			case ZoneColor::COL_ORANGE:      activeColor = orange;     break;
			case ZoneColor::COL_YELLOW:      activeColor = yellow;     break;
			case ZoneColor::COL_RED:         activeColor = red;        break;
			case ZoneColor::COL_LIGHT_BLUE:  activeColor = lightBlue;  break;
			case ZoneColor::COL_LIGHT_GREEN: activeColor = lightGreen; break;
			default: break;
			}

			m_zoneList += activeColor;
			m_cpuTimingList += activeColor;
			m_gpuTimingList += activeColor;
		}

		m_zoneList += zone->mName;
		m_zoneList += "\n";

		m_cpuTimingList += FormatMs(zone->mCpuRollingAverage.GetValue(), kOutputPrecision);
		m_cpuTimingList += "\n";

		m_gpuTimingList += FormatMs(zone->mGpuRollingAverage.GetValue(), kOutputPrecision);
		m_gpuTimingList += "\n";

		// reset to white for the next line
		if (zone->mColor != ZoneColor::COL_WHITE) {
			m_zoneList += white;
			m_cpuTimingList += white;
			m_gpuTimingList += white;
		}
	}

	m_totalCpuFrameTime = "Total: " + FormatMs(mCpuFrameRollingAverage.GetValue(), kOutputPrecision);
	m_totalGpuFrameTime = "Total: " + FormatMs(mGpuFrameRollingAverage.GetValue(), kOutputPrecision);
    m_totalGpuFrameTimeFloat = static_cast<float>(mGpuFrameRollingAverage.GetValue());
}

void OpenGLFrameTimer::CollectReadyGpuFrames() {
	while (mPendingGpuFrames != 0) {
		const TimestampQueries& frame = mGpuFrames[mOldestGpuSlot];
		GLint available = GL_FALSE;
		glGetQueryObjectiv(frame.mEnd, GL_QUERY_RESULT_AVAILABLE, &available);
		if (available != GL_TRUE) return;

		// Once the final timestamp is ready, every preceding query in this frame is also ready.
		mGpuFrameRollingAverage.Push(frame.ReadMilliseconds());
		for (auto& [name, zone] : mZones) {
			const TimestampQueries& queries = zone.mGpuQueries[mOldestGpuSlot];
			if (queries.mFrameId == frame.mFrameId) {
				zone.mGpuRollingAverage.Push(queries.ReadMilliseconds());
			}
		}
		mLastCollectedGpuFrameId = frame.mFrameId;
		mOldestGpuSlot = (mOldestGpuSlot + 1) % kGpuFrameSlots;
		--mPendingGpuFrames;
	}
}

void OpenGLFrameTimer::BeginFrame() {
	++mFrameId;
	if (mFrameId <= kSkipZoneFrames) {
		ClearStrings();
		mCpuFrameRunning = false;
		return;
	}

	mActiveGpuSlot.reset();
	mNextZoneOrder = 0;
	mCpuFrameStartTime = Clock::now();
	mCpuFrameRunning = true;

	CollectReadyGpuFrames();
	// Keep CPU samples if the GPU falls behind and all timestamp slots are still pending.
	if (mPendingGpuFrames == kGpuFrameSlots) return;

	mActiveGpuSlot = (mOldestGpuSlot + mPendingGpuFrames) % kGpuFrameSlots;
	TimestampQueries& frame = mGpuFrames[*mActiveGpuSlot];
	frame.EnsureAllocated();
	frame.mFrameId = mFrameId;
	glQueryCounter(frame.mStart, GL_TIMESTAMP);
}

void OpenGLFrameTimer::EndFrame() {
	if (!mCpuFrameRunning) return;
	const auto endCpu = Clock::now();
	mCpuFrameRollingAverage.Push(std::chrono::duration<double, std::milli>(endCpu - mCpuFrameStartTime).count());
	mCpuFrameRunning = false;

	if (mActiveGpuSlot) {
		glQueryCounter(mGpuFrames[*mActiveGpuSlot].mEnd, GL_TIMESTAMP);
		++mPendingGpuFrames;
		mActiveGpuSlot.reset();
	}

	BuildStringsFromCurrentFrame();

	for (auto it = mZones.begin(); it != mZones.end(); ) {
		Zone& zone = it->second;
		if (zone.mTouchedFrameId != mFrameId && zone.mLastGpuFrameId <= mLastCollectedGpuFrameId) {
			zone.DeleteQueries();
			it = mZones.erase(it);
		}
		else {
			++it;
		}
	}
}

void OpenGLFrameTimer::BeginZone(const std::string& name, OpenGLFrameTimer::ZoneColor color) {
	if (!mCpuFrameRunning) return;

	auto [it, inserted] = mZones.try_emplace(name);
	Zone& zone = it->second;
	if (inserted) zone.mName = name;
	if (zone.mTouchedFrameId != mFrameId) zone.mNestingDepth = 0;

	zone.mColor = color;
	zone.mTouchedFrameId = mFrameId;

	if (zone.mNestingDepth == 0) {
		zone.mCpuStartTime = Clock::now();
		zone.mSubmissionOrder = mNextZoneOrder++;

		if (mActiveGpuSlot) {
			TimestampQueries& queries = zone.mGpuQueries[*mActiveGpuSlot];
			queries.EnsureAllocated();
			queries.mFrameId = 0;
			zone.mLastGpuFrameId = mFrameId;
			glQueryCounter(queries.mStart, GL_TIMESTAMP);
		}
	}

	zone.mNestingDepth += 1;
}

void OpenGLFrameTimer::EndZone(const std::string& name) {
	if (!mCpuFrameRunning) return;

	auto it = mZones.find(name);
	if (it == mZones.end()) return;

	Zone& zone = it->second;
	if (zone.mTouchedFrameId != mFrameId || zone.mNestingDepth == 0) return;

	zone.mNestingDepth -= 1;

	if (zone.mNestingDepth == 0) {
		const auto endCpu = Clock::now();
		zone.mCpuRollingAverage.Push(std::chrono::duration<double, std::milli>(endCpu - zone.mCpuStartTime).count());

		if (mActiveGpuSlot) {
			if constexpr (kStrictZones) {
				GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
				glWaitSync(fence, 0, GL_TIMEOUT_IGNORED);
				glDeleteSync(fence);
			}
			TimestampQueries& queries = zone.mGpuQueries[*mActiveGpuSlot];
			glQueryCounter(queries.mEnd, GL_TIMESTAMP);
			queries.mFrameId = mFrameId;
		}
	}
}

void OpenGLFrameTimer::Reset() {
	for (TimestampQueries& frame : mGpuFrames) {
		frame.Delete();
	}

	for (auto& kv : mZones) {
		kv.second.DeleteQueries();
	}

	mZones.clear();

	mCpuFrameRollingAverage.Clear();
	mGpuFrameRollingAverage.Clear();

	mFrameId = 0;
	mCpuFrameRunning = false;
	mActiveGpuSlot.reset();
	mOldestGpuSlot = 0;
	mPendingGpuFrames = 0;
	mLastCollectedGpuFrameId = 0;

	ClearStrings();
}

const std::string& OpenGLFrameTimer::GetZoneList() const {
	return m_zoneList;
}

const std::string& OpenGLFrameTimer::GetCPUTimingList() const {
	return m_cpuTimingList;
}

const std::string& OpenGLFrameTimer::GetGPUTimingList() const {
	return m_gpuTimingList;
}

bool OpenGLFrameTimer::TryGetZoneTiming(std::string_view zoneName, double& cpuMilliseconds, double& gpuMilliseconds) const {
	const auto zoneIt = mZones.find(std::string(zoneName));
	if (zoneIt == mZones.end()) {
		cpuMilliseconds = 0.0;
		gpuMilliseconds = 0.0;
		return false;
	}

	cpuMilliseconds = zoneIt->second.mCpuRollingAverage.GetValue();
	gpuMilliseconds = zoneIt->second.mGpuRollingAverage.GetValue();
	return true;
}

const std::string& OpenGLFrameTimer::GetTotalCPUFrameTime() const {
	return m_totalCpuFrameTime;
}

const std::string& OpenGLFrameTimer::GetTotalGPUFrameTime() const {
	return m_totalGpuFrameTime;
}

float OpenGLFrameTimer::GetTotalGPUFrameTimeFloat() const  {
    return m_totalGpuFrameTimeFloat;
}

OpenGLFrameTimer::ZoneScope::ZoneScope(OpenGLFrameTimer& timer, const char* name, OpenGLFrameTimer::ZoneColor color) {
	mTimer = &timer;
	mName = name ? name : "";
	mActive = true;
	mTimer->BeginZone(mName, color);
}

OpenGLFrameTimer::ZoneScope::ZoneScope(OpenGLFrameTimer& timer, const std::string& name, OpenGLFrameTimer::ZoneColor color) {
	mTimer = &timer;
	mName = name;
	mActive = true;
	mTimer->BeginZone(mName, color);
}

OpenGLFrameTimer::ZoneScope::~ZoneScope() {
	if (mActive && mTimer) {
		mTimer->EndZone(mName);
	}
}

void OpenGLFrameTimer::ZoneScope::Release() {
	mActive = false;
}

OpenGLFrameTimer::FrameScope::FrameScope(OpenGLFrameTimer& timer) {
	mTimerPtr = &timer;
	mActive = true;
	mTimerPtr->BeginFrame();
}

OpenGLFrameTimer::FrameScope::~FrameScope() {
	if (mActive && mTimerPtr) mTimerPtr->EndFrame();
}

void OpenGLFrameTimer::FrameScope::Release() {
	mActive = false;
}

OpenGLFrameTimer& GetTimer() {
	return gFrameTimer;
}

#endif
