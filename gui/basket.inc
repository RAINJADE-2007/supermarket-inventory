#include <wincodec.h>

// PNG resources 300..338 contain the original OpenMoji artwork.
ID2D1Bitmap* InventorySurface::emoji(int icon){
    using Microsoft::WRL::ComPtr;
    if(icon<0 || icon>=int(icons.size()))return nullptr;
    if(icons[icon])return icons[icon].Get();
    HMODULE module=GetModuleHandleW(nullptr);
    HRSRC res=FindResourceW(module,MAKEINTRESOURCEW(300+icon),MAKEINTRESOURCEW(10));
    if(!res)return nullptr;
    BYTE* data=static_cast<BYTE*>(LockResource(LoadResource(module,res)));
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    if(!data || FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateStream(&stream)) ||
       FAILED(stream->InitializeFromMemory(data,SizeofResource(module,res))) ||
       FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(factory->CreateFormatConverter(&converter)) ||
       FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)) ||
       FAILED(target->CreateBitmapFromWicBitmap(converter.Get(),nullptr,&icons[icon])))return nullptr;
    return icons[icon].Get();
}

void InventorySurface::line(float x,float y,float u,float v,COLORREF color,float weight){
    brush->SetColor(shade(color));
    target->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(u,v),brush.Get(),weight);
}

void InventorySurface::basket(const RECT& rect,const std::vector<int>& items,float highlight,float rise,float amount){
    D2D1_MATRIX_3X2_F old;
    target->GetTransform(&old);
    float scale=(rect.right-rect.left)/160.f;
    target->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale)*
        D2D1::Matrix3x2F::Translation(float(rect.left),rect.top-rise)*old);
    const COLORREF edge=RGB(28,30,32);
    const COLORREF body=RGB(204+int(51*highlight),209-int(9*highlight),214-int(214*highlight));
    auto rounded=[&](float x,float y,float w,float h,float radius,COLORREF c,float border){
        auto shape=D2D1::RoundedRect(D2D1::RectF(x,y,x+w,y+h),radius,radius);
        brush->SetColor(shade(c));target->FillRoundedRectangle(shape,brush.Get());
        brush->SetColor(shade(edge));target->DrawRoundedRectangle(shape,brush.Get(),border);
    };
    // Handle and rear wall sit behind the two rows of merchandise.
    rounded(22,12,116,115,18,RGB(250,250,250),6);
    rounded(9,81,142,59,7,RGB(225,228,230),2);
    int n=int(items.size());
    for(int i=0;i<n;i++){
        float opacity=std::min(1.f,std::max(0.f,amount-i));
        if(opacity==0)continue;
        int row=i/4,cols=std::min(4,n-row*4);
        float side=cols==1&&n==1?85:row?46:cols<=2?66:cols==3?53:45;
        float x=80+(i%4-(cols-1)*.5f)*std::min(59.f,142.f/cols)-side/2;
        float y=(n>4 && !row?19.f:99.f-side)-(1-opacity)*18;
        if(auto image=emoji(items[i]))target->DrawBitmap(image,D2D1::RectF(x,y,x+side,y+side),opacity);
    }
    rounded(11,103,138,51,9,body,2.7f);
    for(int i=0;i<10;i++){
        rounded(19+i*13,115,5,15,2,RGB(86,89,93),1.2f);
        rounded(19+i*13,135,5,11,2,RGB(86,89,93),1.2f);
    }
    rounded(4,97,152,13,5,body,2.7f);
    line(10,100,150,100,RGB(255,255,245),1.5f);
    target->SetTransform(old);
}
