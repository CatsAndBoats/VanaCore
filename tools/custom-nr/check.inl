// Exercise the real render callbacks and queue with small, non-workgroup-aligned textures.
int offlineCheck() {
    Renderer r;
    r.start(nullptr);
    VanaDlssShared s{};
    s.render_w = s.in_w = 5;
    s.render_h = s.in_h = 3;
    s.out_w = 13;
    s.out_h = 9;
    s.generation = 1;
    s.nr = s.reset = 1;
    s.nr_mix = s.nr_colour = s.nr_tone = s.nr_structure = 1.f;
    s.motion_scale_x = s.motion_scale_y = 1.f;
    D3D12_HEAP_PROPERTIES gpu{};
    gpu.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Width = s.in_w;
    desc.Height = s.in_h;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    ComPtr<ID3D12DescriptorHeap> heap;
    check(r.device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)), "Creating test views");
    auto cpu = heap->GetCPUDescriptorHandleForHeapStart();
    r.begin();
    auto clear = [&](ComPtr<ID3D12Resource>& input, DXGI_FORMAT format, const float* rgba) {
        desc.Format = format;
        check(r.device->CreateCommittedResource(&gpu, D3D12_HEAP_FLAG_SHARED, &desc, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               nullptr, IID_PPV_ARGS(&input)), "Creating test input");
        r.device->CreateRenderTargetView(input.Get(), nullptr, cpu);
        r.cmd->ClearRenderTargetView(cpu, rgba, 0, nullptr);
        transition(r.cmd.Get(), input.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON);
        cpu.ptr += r.device->GetDescriptorHandleIncrementSize(hd.Type);
    };
    const float rgba[] = {0.25f, 0.5f, 0.75f, 1.f}, zero[4]{};
    clear(r.color, DXGI_FORMAT_R16G16B16A16_FLOAT, rgba);
    clear(r.depth, DXGI_FORMAT_R32_FLOAT, rgba);
    clear(r.motion, DXGI_FORMAT_R16G16_FLOAT, zero);
    desc.Width = s.out_w;
    desc.Height = s.out_h;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    check(r.device->CreateCommittedResource(&gpu, D3D12_HEAP_FLAG_SHARED, &desc, D3D12_RESOURCE_STATE_COMMON,
                                            nullptr, IID_PPV_ARGS(&r.output)), "Creating test output");
    r.submit();
    r.retire();

    // Keep the producer's views alive and observe the result through its original resource and fence.
    auto color = r.color, depth = r.depth, motion = r.motion, output = r.output;
    ComPtr<ID3D12Fence> fence;
    check(r.device->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&fence)), "Creating test game fence");
    auto share = [&](ID3D12DeviceChild* resource) {
        HANDLE handle;
        check(r.device->CreateSharedHandle(resource, nullptr, GENERIC_ALL, nullptr, &handle), "Sharing test resource");
        return reinterpret_cast<uint64_t>(handle);
    };
    s.color = share(color.Get());
    s.depth = share(depth.Get());
    s.motion = share(motion.Get());
    s.output = share(output.Get());
    s.fence = share(fence.Get());
    r.bind(s);
    if (s.made != s.generation) throw std::runtime_error("Generation not acknowledged");

    D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
    src.pResource = output.Get();
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    UINT64 bytes;
    r.device->GetCopyableFootprints(&desc, 0, 1, 0, &dst.PlacedFootprint, nullptr, nullptr, &bytes);
    D3D12_HEAP_PROPERTIES cpuHeap{};
    cpuHeap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC buffer{D3D12_RESOURCE_DIMENSION_BUFFER, 0, bytes, 1, 1, 1, DXGI_FORMAT_UNKNOWN,
                               {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
    ComPtr<ID3D12Resource> readback;
    check(r.device->CreateCommittedResource(&cpuHeap, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                            nullptr, IID_PPV_ARGS(&readback)), "Creating readback");
    dst.pResource = readback.Get();
    const bool stock = r.plugin.sample && !fs::exists(directory() / L"Look.hlsl");
    for (int pass = 0; pass < 2; ++pass) {
        const UINT64 frame = 1 + pass * 2;
        s.reset = !pass;
        s.nr_intensity = float(pass);
        check(fence->Signal(frame), "Posting test frame");
        r.draw(s, frame);
        r.begin();
        transition(r.cmd.Get(), src.pResource, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE);
        r.cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        transition(r.cmd.Get(), src.pResource, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        r.submit();
        r.retire();
        if (fence->GetCompletedValue() != frame + 1) throw std::runtime_error("Wrong returned fence value");
        void* data = nullptr;
        check(readback->Map(0, nullptr, &data), "Reading pixels");
        const auto* p = static_cast<const BYTE*>(data);
        fprintf(stderr, "Intensity %d: RGBA %u %u %u %u\n", pass, p[0], p[1], p[2], p[3]);
        const int expected[2][4] = {{64, 128, 191, 255}, {55, 128, 201, 255}};
        bool matches = true;
        for (UINT y = 0; stock && y < s.out_h; ++y)
            for (UINT x = 0; x < s.out_w * 4; ++x)
                if (abs(p[y * dst.PlacedFootprint.Footprint.RowPitch + x] - expected[pass][x % 4]) > 1) matches = false;
        D3D12_RANGE noWrites{};
        readback->Unmap(0, &noWrites);
        if (!matches) throw std::runtime_error("Unexpected pixels for stock Example.hlsl");
    }
    report(stock ? "PASS: stock shader pixels and fence" : "PASS: dispatch and fence (custom pixels not graded)");
    return 0;
}
