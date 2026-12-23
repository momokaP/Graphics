#pragma once
#include <DirectXCollision.h>
#include <directxtk12/SimpleMath.h>

struct Frustum
{
	DirectX::SimpleMath::Vector4 planes[6]; // (a, b, c)·p + d ≥ 0 이면 안쪽

	static Frustum FromViewProj(const DirectX::SimpleMath::Matrix& m)
	{
		using DirectX::SimpleMath::Vector4;
		const Vector4 c0(m._11, m._21, m._31, m._41);
		const Vector4 c1(m._12, m._22, m._32, m._42);
		const Vector4 c2(m._13, m._23, m._33, m._43);
		const Vector4 c3(m._14, m._24, m._34, m._44);
		Frustum f;
		f.planes[0] = c3 + c0; f.planes[1] = c3 - c0; // −w ≤ x ≤ w
		f.planes[2] = c3 + c1; f.planes[3] = c3 - c1; // −w ≤ y ≤ w
		f.planes[4] = c2; f.planes[5] = c3 - c2; // D3D: 0 ≤ z ≤ w
		return f;
	}

	// 평면 하나라도 상자 전체가 바깥이면 false. testNear = false: 가까운 평면 무시 (팬케이킹하는 그림자 캐스터)
	bool Intersects(const DirectX::BoundingBox& b, bool testNear = true) const
	{
		for (int i = 0; i < 6; ++i)
		{
			if (i == 4 && !testNear) continue;
			const auto& p = planes[i];
			// 평면 법선 쪽으로 가장 멀리 있는 꼭짓점(p - vertex)도 바깥이면 상자 전체가 바깥
			const float x = b.Center.x + (p.x >= 0.0f ? b.Extents.x : -b.Extents.x);
			const float y = b.Center.y + (p.y >= 0.0f ? b.Extents.y : -b.Extents.y);
			const float z = b.Center.z + (p.z >= 0.0f ? b.Extents.z : -b.Extents.z);
			if (p.x * x + p.y * y + p.z * z + p.w < 0.0f) return false;
		}
		return true;
	}
};