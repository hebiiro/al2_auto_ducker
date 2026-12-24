#include "pch.h"

namespace apn::auto_ducker
{
	//
	// このクラスは各クラスから共通して使用されるグローバル変数を保持します。
	//
	inline struct hive_t
	{
		//
		// プラグインの名前と情報です。
		//
		COMMON_PLUGIN_TABLE common_plugin_table
		{
			L"自動ダッキング",
			L"🐍自動ダッキング🔖r2",
		};

		//
		// コンフィグハンドルです。
		//
		CONFIG_HANDLE* config = {};

		//
		// ログハンドルです。
		//
		LOG_HANDLE* logger = {};

		//
		// 編集ハンドルです。
		//
		EDIT_HANDLE* edit = {};
	} hive;

	//
	// フィルタ項目の定義です。
	//
	namespace filter_item
	{
		//
		// フィルタ項目です。
		//
		auto opacity = FILTER_ITEM_TRACK { L"不透明度 (%)", 0, 0, 100 };
		FILTER_ITEM_TRACK volumes[2] = {
			{ L"音量L (%)", 0, 0, 100 },
			{ L"音量R (%)", 0, 0, 100 },
		};
		auto target_layer = FILTER_ITEM_TRACK(L"対象レイヤー", 1, 1, 1000);
		auto nb_target_layers = FILTER_ITEM_TRACK(L"対象レイヤー数", 1, 1, 100);
		auto fadein = FILTER_ITEM_TRACK(L"開始フェード (秒)", 0, 0, 10, 0.1);
		auto fadeout = FILTER_ITEM_TRACK(L"終了フェード (秒)", 0, 0, 10, 0.1);
		auto blank_start = FILTER_ITEM_TRACK(L"開始延長 (秒)", 0, -10, 10, 0.1);
		auto blank_end = FILTER_ITEM_TRACK(L"終了延長 (秒)", 0, -10, 10, 0.1);

		//
		// フィルタ項目の配列です。
		//
		void* array[] =
		{
			&opacity,
			&volumes[0], &volumes[1],
			&target_layer, &nb_target_layers,
			&fadein, &fadeout,
			&blank_start, &blank_end,
			nullptr,
		};
	}

	//
	// ゲインを取得します。
	//
	std::optional<float> get_gain(auto* arg)
	{
		MY_TRACE_FUNC("");

		// 戻り値のゲインです。
		std::optional<float> gain;

		// フレームレートが無効の場合は何もしません。
		if (arg->scene->rate <= 0 || arg->scene->scale <= 0) return gain;

		// 秒をフレームに変換する倍率を算出します。
		auto sec_to_frame =  1.0f * arg->scene->rate / arg->scene->scale;

		// フレームを秒に変換する倍率を算出します。
//		auto frame_to_sec =  1.0f / arg->scene->rate * arg->scene->scale;

		// 各フィルタ項目をフレーム単位で取得します。
		auto fadein = (int)(filter_item::fadein.value * sec_to_frame);
		auto fadeout = (int)(filter_item::fadeout.value * sec_to_frame);
		auto blank_start = (int)(filter_item::blank_start.value * sec_to_frame);
		auto blank_end = (int)(filter_item::blank_end.value * sec_to_frame);

		// 編集情報は取得できません。
		// ※arg->edit->infoはnullptrなので使用できません。
		// ※フィルタプラグインではEDIT_HANDLEも取得できません。
		// レイヤーが存在するかどうかを確認するAPIも存在しません。
		// よって、最大レイヤー数は取得できません。

		// 現在フレームを取得します。
		auto current_frame = arg->object->origin_frame;

		// 対象レイヤーを取得します。
		auto target_layer = (int)filter_item::target_layer.value - 1;

		// 対象レイヤー数を取得します。
		auto nb_target_layers = (int)filter_item::nb_target_layers.value;

		// 検索開始レイヤーです。
		auto find_layer_start = target_layer;

		// 検索終了レイヤーです。
		auto find_layer_end = find_layer_start + nb_target_layers;

		// 検索範囲のレイヤーを走査します。
		for (auto layer = find_layer_start; layer < find_layer_end; layer++)
		{
			// レイヤーが無効の場合は何もしません。
			if (!arg->edit->get_layer_enable(layer)) continue;

			// 検索位置です。
			auto frame = arg->object->frame_s - blank_start - fadein;

			// オブジェクトを検索します。
			while (auto object = arg->edit->find_object(layer, frame))
			{
				// タイムライン上でのオブジェクトの位置を取得します。
				auto object_layer_frame = arg->edit->get_object_layer_frame(object);

				// 検索位置を次に進めます。
				frame = object_layer_frame.end + 1;

				//
				// この関数はゲインをセットします。
				//
				const auto set_gain = [&gain](float value)
				{
					gain = gain ? std::max(gain.value(), value) : value;
				};

				// fade_start extended_start オブジェクト extended_end fade_end

				// 開始位置と終了位置を延長した位置を算出します。
				const auto extended_start = object_layer_frame.start - blank_start;
				const auto extended_end = object_layer_frame.end + blank_end;

				// フェード位置を算出します。
				const auto fade_start = extended_start - fadein;
				const auto fade_end = extended_end + fadeout;

				// 現在フレームがダッキング範囲内の場合は
				if (fade_start <= current_frame && current_frame <= fade_end)
				{
					// 現在フレームが開始フェード内の場合は
					if (fade_start <= current_frame && current_frame < extended_start)
					{
						// ゲインをセットします。
						set_gain((float)(current_frame - fade_start) / fadein);
					}
					// 現在フレームが終了フェード内の場合は
					else if (extended_end <  current_frame && current_frame <= fade_end)
					{
						// ゲインをセットします。
						set_gain((float)(fade_end - current_frame) / fadeout);
					}
					// それ以外の場合は
					else
					{
						// ゲインを最大にします。
						gain = 1.0f;
					}
				}
			}
		}

		// ゲインを返します。
		return gain;
	}

	//
	// 補正倍率を返します。
	//
	inline float get_scale(auto value, float gain)
	{
		return std::lerp(1.0f, (float)value / 100, gain);
	}

	//
	// フィルタの映像処理です。
	//
	bool func_proc_video(FILTER_PROC_VIDEO* video)
	{
		//
		// この関数は不透明度をゲインします。
		// ゲインは「0.0f～1.0f」の範囲です。
		// 補正倍率は「1.0f～ユーザーが指定した倍率」にマップされます。
		//
		constexpr auto gain_opacity = [](FILTER_PROC_VIDEO* video, float gain)
		{
			MY_TRACE_FUNC("{/}", gain);

			// 不透明度に補正倍率を乗算します。
			video->param->alpha *= get_scale(filter_item::opacity.value, gain);
		};

		// ゲインを取得します。
		if (auto gain = get_gain(video))
		{
			// 不透明度をゲインします。
			gain_opacity(video, gain.value());
		}

		return true;
	}

	//
	// フィルタの音声処理です。
	//
	bool func_proc_audio(FILTER_PROC_AUDIO* audio)
	{
		//
		// この関数は音量をゲインします。
		// ゲインは「0.0f～1.0f」の範囲です。
		// 音量倍率は「1.0f～ユーザーが指定した倍率」にマップされます。
		//
		constexpr auto gain_volume = [](FILTER_PROC_AUDIO* audio, float gain)
		{
			MY_TRACE_FUNC("{/}", gain);

			// 音量をゲインします。
			audio->param->vol_l *= get_scale(filter_item::volumes[0].value, gain);
			audio->param->vol_r *= get_scale(filter_item::volumes[1].value, gain);
		};

		// ゲインを取得します。
		if (auto gain = get_gain(audio))
		{
			// 音量をゲインします。
			gain_volume(audio, gain.value());
		}

		return true;
	}

	//
	// コンフィグハンドルを取得します。
	//
	EXTERN_C void InitializeConfig(CONFIG_HANDLE* config)
	{
		// コンフィグハンドルを取得します。
		hive.config = config;
	}

	//
	// ログハンドルを取得します。
	//
	EXTERN_C void InitializeLogger(LOG_HANDLE* logger)
	{
		// ログハンドルを取得します。
		hive.logger = logger;
	}

	//
	// コモンプラグインテーブルを返します。
	//
	EXTERN_C COMMON_PLUGIN_TABLE* GetCommonPluginTable()
	{
		// コモンプラグインテーブルを返します。
		return &hive.common_plugin_table;
	}

	//
	// プラグインを登録します。
	//
	EXTERN_C void RegisterPlugin(HOST_APP_TABLE* host)
	{
		// 編集ハンドルを取得します。
		hive.edit = host->create_edit_handle();

		// フィルタプラグインテーブルです。
		static FILTER_PLUGIN_TABLE filter_plugin_table =
		{
			FILTER_PLUGIN_TABLE::FLAG_VIDEO |
			FILTER_PLUGIN_TABLE::FLAG_AUDIO |
			FILTER_PLUGIN_TABLE::FLAG_FILTER |
			0,
			hive.common_plugin_table.name,
			L"切り替え効果",
			hive.common_plugin_table.information,
			filter_item::array,
			func_proc_video,
			func_proc_audio,
		};

		// フィルタを登録します。
		host->register_filter_plugin(&filter_plugin_table);
	}

	//
	// エントリポイントです。
	//
	EXTERN_C BOOL APIENTRY DllMain(HMODULE instance, DWORD reason, LPVOID reserved)
	{
		switch (reason)
		{
		case DLL_PROCESS_ATTACH:
			{
				// サブスレッドが起動する度にこのDllMain()が呼ばれるのを防ぎます。
				::DisableThreadLibraryCalls(instance);

				break;
			}
		case DLL_PROCESS_DETACH:
			{
				break;
			}
		}

		return TRUE;
	}
}
