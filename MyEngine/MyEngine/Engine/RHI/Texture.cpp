#include "stdafx.h"
#include "RHI/Texture.h"
#include "DXSampleHelper.h"
#include <directxtk12/ResourceUploadBatch.h>
#include <directxtk12/WICTextureLoader.h>
#include <directxtk12/DDSTextureLoader.h>

namespace
{
    DXGI_FORMAT DepthToTypeless(DXGI_FORMAT f)
    {
        switch (f)
        {
        case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_TYPELESS;
        case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24G8_TYPELESS;
        case DXGI_FORMAT_D16_UNORM: return DXGI_FORMAT_R16_TYPELESS;
        default: return f;
        }
    }

    DXGI_FORMAT DepthToSrv(DXGI_FORMAT f)
    {
        switch (f)
        {
        case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
        case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        case DXGI_FORMAT_D16_UNORM: return DXGI_FORMAT_R16_UNORM;
        default: return f;
        }
    }
}

void Texture::CreateRenderTarget(ID3D12Device* device, DescriptorHeap& rtvHeap, DescriptorHeap& srvHeap,
    UINT width, UINT height, DXGI_FORMAT format,
    const float clearColor[4], const wchar_t* name)
{
    memcpy(m_clearColor, clearColor, sizeof(m_clearColor));

    D3D12_CLEAR_VALUE clear = {};          // 최적화 클리어 값: Clear 때 같은 색을 쓰면 빠름
    clear.Format = format;
    memcpy(clear.Color, clearColor, sizeof(clear.Color));

    auto heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    auto desc = CD3DX12_RESOURCE_DESC::Tex2D(format, width, height, 1, 1, 1, 0,
        D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);

    m_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;   // 평소 상태는 SRV, 그릴 때만 RT로
    ThrowIfFailed(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, m_state,
        &clear, IID_PPV_ARGS(m_resource.ReleaseAndGetAddressOf())));
    SetName(name);
    m_isCube = false;

    if (!rtv.IsValid()) rtv = rtvHeap.Allocate();
    if (!srv.IsValid()) srv = srvHeap.Allocate();
    device->CreateRenderTargetView(m_resource.Get(), nullptr, rtv.cpu);
    WriteSrv(device);
}

bool Texture::LoadWIC(ID3D12Device* device, DirectX::ResourceUploadBatch& upload,
    const std::filesystem::path& path, bool srgb)
{
    HRESULT hr = DirectX::CreateWICTextureFromFileEx(device, upload, path.c_str(), 0,
        D3D12_RESOURCE_FLAG_NONE,
        (srgb ? DirectX::WIC_LOADER_FORCE_SRGB : DirectX::WIC_LOADER_IGNORE_SRGB) | DirectX::WIC_LOADER_MIP_AUTOGEN,
        m_resource.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return false;            // 모델 텍스처는 없을 수도 있으니 예외 대신 false

    // ResourceUploadBatch는 복사 후 PIXEL_SHADER_RESOURCE로 전환함
    // → 모든 셰이더 단계(5-5 도메인 셰이더 포함)가 읽을 수 있게 한 단계 더
    upload.Transition(m_resource.Get(),
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
        D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
    m_state = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
    m_isCube = false;
    SetName(path.filename().c_str());
    return true;
}

void Texture::LoadDDS(ID3D12Device* device, DirectX::ResourceUploadBatch& upload,
    const std::filesystem::path& path)
{
    ThrowIfFailed(DirectX::CreateDDSTextureFromFileEx(device, upload, path.c_str(), 0,
        D3D12_RESOURCE_FLAG_NONE, DirectX::DDS_LOADER_DEFAULT,
        m_resource.ReleaseAndGetAddressOf(), nullptr, &m_isCube));
    
    // ResourceUploadBatch는 복사 후 PIXEL_SHADER_RESOURCE로 전환함
        // → 모든 셰이더 단계(5-5 도메인 셰이더 포함)가 읽을 수 있게 한 단계 더
    upload.Transition(m_resource.Get(),
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
        D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
    m_state = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;

    SetName(path.filename().c_str());
}

void Texture::CreateSrv(ID3D12Device* device, DescriptorHeap& srvHeap)
{
    if (!srv.IsValid()) srv = srvHeap.Allocate();
    WriteSrv(device);
}

void Texture::CreateUavTexture(ID3D12Device* device, DescriptorHeap& srvHeap, UINT width, UINT height, DXGI_FORMAT format, const wchar_t* name)
{
    auto heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    auto desc = CD3DX12_RESOURCE_DESC::Tex2D(format, width, height, 1, 1, 1, 0,
        D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

    m_state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    ThrowIfFailed(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, m_state,
        nullptr, IID_PPV_ARGS(m_resource.ReleaseAndGetAddressOf())));
    SetName(name);
    m_isCube = false;

    if (!srv.IsValid()) srv = srvHeap.Allocate();
    if (!uav.IsValid()) uav = srvHeap.Allocate();
    WriteSrv(device);

    D3D12_UNORDERED_ACCESS_VIEW_DESC u = {};
    u.Format = format;
    u.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    device->CreateUnorderedAccessView(m_resource.Get(), nullptr, &u, uav.cpu);
}

void Texture::WriteSrvTo(ID3D12Device* device, D3D12_CPU_DESCRIPTOR_HANDLE dst) const
{
    const D3D12_RESOURCE_DESC d = m_resource->GetDesc();
    D3D12_SHADER_RESOURCE_VIEW_DESC desc = {};
    desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    desc.Format = (m_srvFormat != DXGI_FORMAT_UNKNOWN) ? m_srvFormat : d.Format;
    if (m_isCube)
    {
        desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        desc.TextureCube.MipLevels = d.MipLevels;
    }
    else if (d.DepthOrArraySize > 1)
    {
        desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
        desc.Texture2DArray.MipLevels = d.MipLevels;
        desc.Texture2DArray.ArraySize = d.DepthOrArraySize;
    }
    else
    {
        desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        desc.Texture2D.MipLevels = d.MipLevels;
    }
    device->CreateShaderResourceView(m_resource.Get(), &desc, dst);
}

void Texture::WriteNullSrv(ID3D12Device* device, D3D12_CPU_DESCRIPTOR_HANDLE dst)
{
    D3D12_SHADER_RESOURCE_VIEW_DESC d = {};
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    d.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(nullptr, &d, dst);
}

void Texture::CreateDepth(ID3D12Device* device, DescriptorHeap& dsvHeap, DescriptorHeap* srvHeap, UINT width, UINT height, DXGI_FORMAT format, const wchar_t* name, UINT arraySize)
{
    D3D12_CLEAR_VALUE clear = {};
    clear.Format = format; // 클리어 값은 DSV 포맷(D32_FLOAT)으로
    clear.DepthStencil.Depth = 1.0f;

    const bool readable = (srvHeap != nullptr);
    auto heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
    auto desc = CD3DX12_RESOURCE_DESC::Tex2D(readable ? DepthToTypeless(format) : format,
        width, height, UINT16(arraySize), 1, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);

    m_state = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    ThrowIfFailed(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, m_state,
        &clear, IID_PPV_ARGS(m_resource.ReleaseAndGetAddressOf())));
    SetName(name);
    m_isCube = false;

    if (!dsv.IsValid()) dsv = dsvHeap.Allocate(arraySize);
    m_dsvIncrement = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    for (UINT i = 0; i < arraySize; ++i)
    {
        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
        dsvDesc.Format = format;
        if (arraySize > 1)
        {
            dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
            dsvDesc.Texture2DArray.FirstArraySlice = i;
            dsvDesc.Texture2DArray.ArraySize = 1;
        }
        else
            dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(m_resource.Get(), &dsvDesc, DsvSlice(i));
    }
    
    if (readable)
    {
        m_srvFormat = DepthToSrv(format);
        if (!srv.IsValid()) srv = srvHeap->Allocate();
        WriteSrv(device);
    }
}

void Texture::WriteSrv(ID3D12Device* device)
{
    WriteSrvTo(device, srv.cpu);
}