#pragma once
#include <directxtk12/SimpleMath.h>

// 위치·회전·스케일을 원본으로 저장하고, 행렬은 필요할 때 만든다
//   회전은 쿼터니언(항상 단위 길이로 유지). 오일러는 편집·표시용 변환만 제공
struct Transform
{
	using Vector3 = DirectX::SimpleMath::Vector3;
	using Quaternion = DirectX::SimpleMath::Quaternion;
	using Matrix = DirectX::SimpleMath::Matrix;

	Vector3 position{ 0.0f, 0.0f, 0.0f };
	Quaternion rotation = Quaternion::Identity;
	Vector3 scale{ 1.0f, 1.0f, 1.0f };

	Matrix World() const
	{
		return Matrix::CreateScale(scale) *
			Matrix::CreateFromQuaternion(rotation) *
			Matrix::CreateTranslation(position);
	}

	// ── 오일러 변환 (라디안, x = pitch, y = yaw, z = roll) ──
	//   ToEuler와 CreateFromYawPitchRoll은 같은 순서(Z → X → Y)의 짝
	Vector3 EulerRadians() const { return rotation.ToEuler(); }
	void SetEulerRadians(const Vector3& e)
	{
		rotation = Quaternion::CreateFromYawPitchRoll(e.y, e.x, e.z);
		rotation.Normalize();
	}
};